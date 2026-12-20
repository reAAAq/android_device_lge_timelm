// SPDX-License-Identifier: Apache-2.0
/* Device-specific H4 attach for the downstream Qualcomm GENI serial driver. */
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

/* Linux 4.19 ioctls missing from the Gingerbread Bionic headers. */
#define GENI_PM_GET 0x544d
#define GENI_PM_PUT 0x544e
#define HCI_UART_SET_PROTO _IOW('U', 200, int)

int main(void)
{
    int hci = 15; /* N_HCI */
    int tty = open("/dev/ttyHS0", O_RDWR | O_NOCTTY);
    struct termios port;
    if (tty < 0) {
        perror("open ttyHS0");
        return 1;
    }

    /* H4 cannot wake GENI using Qualcomm's in-band handshake. Tie the
     * clock request to this TTY. On final close GENI synchronously drops
     * outstanding ioctl votes before it frees the RX wake IRQ. */
    if (ioctl(tty, GENI_PM_GET, 0) || tcgetattr(tty, &port)) goto fail;
    cfmakeraw(&port);
    port.c_cflag |= CLOCAL | CREAD | CRTSCTS;
    if (cfsetispeed(&port, B115200) || cfsetospeed(&port, B115200) ||
        tcsetattr(tty, TCSANOW, &port) || tcflush(tty, TCIOFLUSH) ||
        ioctl(tty, TIOCSETD, &hci) || ioctl(tty, HCI_UART_SET_PROTO, 0))
        goto fail;

    /* init terminates this process when the framework disables Bluetooth.
     * Return early on a controller hangup or a transport error. */
    {
        struct pollfd watch = {tty, 0, 0};
        poll(&watch, 1, -1);
    }
    ioctl(tty, GENI_PM_PUT, 0);
    close(tty);
    return 1;
fail:
    perror("attach H4");
    close(tty);
    return 1;
}
