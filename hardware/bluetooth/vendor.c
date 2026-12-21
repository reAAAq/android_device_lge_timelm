// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "TimelmH4"
#include <bt_vendor_lib.h>
#include <cutils/log.h>
#include <cutils/properties.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static const bt_vendor_callbacks_t *callbacks;
static int uart = -1;

static void close_uart(void)
{
    if (uart >= 0) close(uart);
    uart = -1;
}

static int power(int on)
{
    if (!on) close_uart();
    /* rfkill requires CAP_NET_ADMIN. Leave the capability in init and
     * request one of two fixed operations through the bluetooth UID. */
    const char *value = on ? "1" : "0";
    const char *state = "/dev/timelm-bt/state";
    int i;
    if (access(state, R_OK) || property_set("bluetooth.timelm.power", value))
        return -1;
    for (i = 0; i < 100; ++i) {
        char got;
        int fd = open(state, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return -1;
        int ok = read(fd, &got, 1) == 1 && got == value[0];
        close(fd);
        if (ok) {
            if (on) usleep(200000);
            return 0;
        }
        usleep(10000);
    }
    ALOGE("rfkill timed out switching to %s", value);
    return -1;
}

static int vote(int fd)
{
    int status;
    pid_t child = fork(), done;
    if (child < 0) return -1;
    if (!child) {
        if (dup2(fd, 0) < 0 || fcntl(0, F_SETFD, 0) < 0) _exit(126);
        char *args[] = {"/bin/geni-vote", NULL};
        char *env[] = {NULL};
        execve(args[0], args, env);
        _exit(127);
    }
    do { done = waitpid(child, &status, 0); } while (done < 0 && errno == EINTR);
    return done == child && WIFEXITED(status) && !WEXITSTATUS(status) ? 0 : -1;
}

static int open_uart(int *channels)
{
    struct termios cfg;
    int i;
    if (!channels || uart >= 0) return 0;
    uart = open("/dev/ttyHS0", O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (uart < 0 || vote(uart) || tcgetattr(uart, &cfg)) goto fail;
    cfmakeraw(&cfg);
    cfg.c_cflag |= CLOCAL | CREAD | CRTSCTS;
    cfg.c_cc[VMIN] = 1;
    cfg.c_cc[VTIME] = 0;
    if (cfsetispeed(&cfg, B115200) || cfsetospeed(&cfg, B115200) ||
        tcsetattr(uart, TCSANOW, &cfg) || tcflush(uart, TCIOFLUSH) ||
        fcntl(uart, F_SETFL, 0)) goto fail;
    for (i = 0; i < CH_MAX; ++i) channels[i] = uart;
    ALOGI("GENI H4 ready at 115200 RTS/CTS");
    return 1;
fail:
    ALOGE("UART setup failed (fd=%d errno=%d)", uart, errno);
    close_uart();
    return 0;
}

static int init(const bt_vendor_callbacks_t *cb, unsigned char *address)
{
    (void)address;
    if (!cb || cb->size < sizeof(*cb) || callbacks) return -1;
    callbacks = cb;
    return 0;
}

static int op(bt_vendor_opcode_t code, void *param)
{
    /* bte_main_disable() calls cleanup() before set_power(OFF).
     * The final power-down needs no callback or live UART. */
    if (code == BT_VND_OP_POWER_CTRL) {
        if (!param) return -1;
        int state = *(int *)param;
        if (state == BT_VND_PWR_OFF) return power(0);
        if (state == BT_VND_PWR_ON && callbacks) return power(1);
        return -1;
    }
    if (!callbacks) return -1;
    switch (code) {
    case BT_VND_OP_USERIAL_OPEN:
        return open_uart(param);
    case BT_VND_OP_USERIAL_CLOSE:
        close_uart();
        return 0;
    case BT_VND_OP_EPILOG:
        /* The serial close operation owns UART teardown on this board. */
        if (!callbacks->epilog_cb) return -1;
        callbacks->epilog_cb(BT_VND_OP_RESULT_SUCCESS);
        return 0;
    case BT_VND_OP_FW_CFG:
        /* The board boots in H4 mode. There is no patch download here. */
        callbacks->fwcfg_cb(uart < 0 ? BT_VND_OP_RESULT_FAIL : BT_VND_OP_RESULT_SUCCESS);
        return 0;
    case BT_VND_OP_GET_LPM_IDLE_TIMEOUT:
        *(uint32_t *)param = 0;
        return 0;
    case BT_VND_OP_LPM_SET_MODE:
        /* Keep GENI voted until close. Do not promise controller wake signalling. */
        callbacks->lpm_cb(*(uint8_t *)param == BT_VND_LPM_DISABLE ?
                          BT_VND_OP_RESULT_SUCCESS : BT_VND_OP_RESULT_FAIL);
        return 0;
    case BT_VND_OP_SCO_CFG:
        callbacks->scocfg_cb(BT_VND_OP_RESULT_FAIL);
        return 0;
    default:
        return -1;
    }
}

static void cleanup(void)
{
    close_uart();
    callbacks = NULL;
}

const bt_vendor_interface_t BLUETOOTH_VENDOR_LIB_INTERFACE = {
    sizeof(bt_vendor_interface_t), init, op, cleanup
};
