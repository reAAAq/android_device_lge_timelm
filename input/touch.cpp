// SPDX-License-Identifier: Apache-2.0
// Translate SW42902 Type B updates to complete Gingerbread Type A frames.
// The diagnostic source and triggers only exist in --trial mode.
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <unistd.h>
#include <stdio.h>
#include <fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "navigation.h"

enum { SLOT=0x2f, MAJOR=0x30, X=0x35, Y=0x36, ID=0x39, PRESSURE=0x3a, MT_REPORT=2, N=10 };
static const char sourceName[]="Timelm trial B";
static const char sinkName[]="Timelm CM7 touchscreen";
static int out=-1;
static int fixture=-1;
static void stop(const char *msg) {
    fprintf(stderr,"FAIL E8.7 %s errno=%d\n",msg,errno);
    exit(1);
}
static void check(bool ok,const char *msg) { if (!ok) stop(msg); }
static void set(int fd,int op,int val) {
    check(ioctl(fd,op,val)==0,"uinput capability");
}
static int createDevice(bool b) {
    int fd=open("/dev/uinput",O_WRONLY);
    check(fd>=0,"open uinput");
    uinput_user_dev u={};
    strcpy(u.name,b?sourceName:sinkName);
    u.id.bustype=0x06;
    u.id.vendor=0x1004; u.id.product=b?0x0086:0x0087; u.id.version=1;
    set(fd,UI_SET_EVBIT,EV_ABS);
    set(fd,UI_SET_EVBIT,EV_KEY);
    set(fd,UI_SET_KEYBIT,BTN_TOUCH);
    if (!b) {
        set(fd,UI_SET_KEYBIT,KEY_HOME);
        set(fd,UI_SET_KEYBIT,KEY_BACK);
        set(fd,UI_SET_KEYBIT,KEY_MENU);
    }
    int axes[]={X,Y,ID,PRESSURE,b?SLOT:MAJOR};
    for (unsigned i=0;i<sizeof(axes)/sizeof(axes[0]);i++) set(fd,UI_SET_ABSBIT,axes[i]);
    u.absmax[X]=nav::PanelWidth; u.absmax[Y]=b?nav::PanelHeight:nav::Content;
    u.absmax[ID]=b?65535:N-1;
    u.absmax[PRESSURE]=255;
    if (b) u.absmax[SLOT]=N-1;
    else u.absmax[MAJOR]=255;
    check(write(fd,&u,sizeof(u))==sizeof(u),"uinput setup");
    check(ioctl(fd,UI_DEV_CREATE)==0,"uinput create");
    return fd;
}
static int reader(const char *path,const char *name,bool b) {
    int fd=open(path,O_RDONLY|O_NONBLOCK);
    check(fd>=0,path);
    char actual[100]={};
    check(ioctl(fd,EVIOCGNAME(sizeof(actual)),actual)>0 && !strcmp(actual,name),"input name");
    int axes[]={X,Y,SLOT}, max[]={nav::PanelWidth,b?nav::PanelHeight:nav::Content,9};
    for (int i=0;i<(b?3:2);i++) {
        input_absinfo a={};
        check(ioctl(fd,EVIOCGABS(axes[i]),&a)==0 && !a.minimum && a.maximum==max[i],"axis range");
    }
    printf("opened %s axes=%dx%d type=%c\n",actual,max[0],max[1],b?'B':'A');
    return fd;
}
static void sendEvent(int fd,int type,int code,int value) {
    input_event e={};
    e.type=type; e.code=code; e.value=value;
    check(write(fd,&e,sizeof(e))==sizeof(e),"send event");
}
static void absEvent(int fd,int code,int value) { sendEvent(fd,EV_ABS,code,value); }
static void syncFrame(int fd) { sendEvent(fd,EV_SYN,SYN_REPORT,0); }
// Feedback has no authority over input. A stopped compositor must not block a key up.
static void indicate(unsigned char state) {
    static int fd=-1;
    if (fd<0) {
        sockaddr_un a={};
        a.sun_family=AF_UNIX;
        strcpy(a.sun_path,nav::Channel);
        fd=socket(AF_UNIX,SOCK_STREAM,0);
        if (fd<0) return;
        if (fcntl(fd,F_SETFL,O_NONBLOCK)<0 || connect(fd,(sockaddr *)&a,sizeof(a))) {
            close(fd); fd=-1; return;
        }
    }
    if (send(fd,&state,1,MSG_NOSIGNAL)!=1) { close(fd); fd=-1; }
}
static const int keys[]={KEY_BACK,KEY_HOME,KEY_MENU};
struct Contact { bool down; int x,y,pressure,route; };
struct Converter {
    int slot;
    Contact finger[N];
    bool dropping;
    int held; // Linux key code or zero
    unsigned frames,downs,ups;
    bool active() const {
        for (int i=0;i<N;i++) if (finger[i].down) return true;
        return false;
    }
    void emit() {
        int next=0,button=nav::None;
        bool touching=false;
        for (int i=0;i<N;i++) {
            Contact &p=finger[i];
            if (!p.down) continue;
            p.route=nav::route(p.route,p.x,p.y);
            if (p.route==nav::App) touching=true;
            else if (p.route>=0 && p.route<nav::None) {
                if (next || (held && held!=keys[p.route])) p.route=nav::Canceled;
                else { button=p.route; next=keys[button]; }
            }
        }
        if (held!=next) {
            if (held) sendEvent(out,EV_KEY,held,0);
            if (next) sendEvent(out,EV_KEY,next,1);
            held=next;
            indicate(button);
            if (fixture>=0) printf("navigation key=%d\n",held);
        }
        sendEvent(out,EV_KEY,BTN_TOUCH,touching);
        for (int i=0;i<N;i++) {
            Contact &p=finger[i];
            if (!p.down || p.route!=nav::App) continue;
            absEvent(out,ID,i);
            absEvent(out,X,p.x);
            absEvent(out,Y,nav::clipY(p.y));
            absEvent(out,MAJOR,8);
            absEvent(out,PRESSURE,p.pressure>0?p.pressure:1);
            sendEvent(out,EV_SYN,MT_REPORT,0);
        }
        if (!touching) sendEvent(out,EV_SYN,MT_REPORT,0);
        syncFrame(out);
        frames++;
    }
    void consume(const input_event &e) {
        if (e.type==EV_SYN) {
            if (e.code==3) {
                dropping=true;
                memset(finger,0,sizeof(finger));
                emit();
            } else if (e.code==SYN_REPORT) {
                if (dropping) dropping=false; else emit();
            }
            return;
        }
        if (dropping || e.type!=EV_ABS) return;
        if (e.code==SLOT) { slot=e.value; return; }
        if (slot<0 || slot>=N) return;
        Contact &p=finger[slot];
        switch(e.code) {
        case ID:
            p.down=e.value>=0;
            if (p.down) { p.route=nav::Pending; ++downs; } else ++ups;
            break;
        case X: p.x=e.value; break;
        case Y: p.y=e.value; break;
        case PRESSURE: p.pressure=e.value; break;
        }
    }
    void receive(int fd) {
        input_event events[64];
        int bytes=read(fd,events,sizeof(events));
        if (bytes<0 && (errno==EINTR || errno==EAGAIN)) return;
        check(bytes>0 && bytes%sizeof(*events)==0,"read evdev");
        for (unsigned i=0;i<bytes/sizeof(*events);i++) consume(events[i]);
    }
};
static void waitInput(int fd) {
    pollfd p={fd,POLLIN,0};
    check(poll(&p,1,1500)==1 && (p.revents&POLLIN),"event timeout");
}
static void down(int slot,int x,int y) {
    absEvent(fixture,SLOT,slot);
    absEvent(fixture,ID,1200+slot);
    absEvent(fixture,X,x);
    absEvent(fixture,Y,y);
    absEvent(fixture,PRESSURE,45);
}
static void up(int slot) {
    absEvent(fixture,SLOT,slot);
    absEvent(fixture,ID,-1);
}
static Converter test;
static int fromTest=-1;
static void deliver() {
    unsigned f=test.frames;
    syncFrame(fixture);
    do { waitInput(fromTest); test.receive(fromTest); } while (f==test.frames);
}
// Read the generated device through evdev, including a motion that changes one axis only.
static void probe(int sink,int mask,int x0) {
    deliver();
    int x=-1,y=-1,id=-1,seen=0;
    for (;;) {
        input_event e;
        waitInput(sink);
        check(read(sink,&e,sizeof(e))==sizeof(e),"loopback");
        if (e.type==EV_ABS) {
            if (e.code==ID) id=e.value;
            if (e.code==X) x=e.value;
            if (e.code==Y) y=e.value;
        } else if (e.type==EV_SYN && e.code==MT_REPORT && id>=0) {
            check((id==0 && x==x0 && y==400) || (id==7 && x==910 && y==1800),"contact state");
            seen|=1<<id;
            x=y=id=-1;
        } else if (e.type==EV_SYN && e.code==SYN_REPORT) {
            check(seen==mask,"contact mask");
            printf("loopback mask=%x\n",seen);
            return;
        }
    }
}
int main(int argc,char **argv) {
    setbuf(stdout,NULL);
    bool trial=argc==2 && !strcmp(argv[1],"--trial");
    bool vm=trial && access("/run/e7-vm",F_OK)==0;
    int raw=vm?-1:reader("/dev/timelm-raw","touch_dev",true);
    out=createDevice(false);
    if (trial) {
        fixture=createDevice(true);
        for (int i=0;i<150 && (access("/dev/timelm-test",F_OK) || access("/dev/input/event0",F_OK));++i)
            usleep(40000);
        fromTest=reader("/dev/timelm-test",sourceName,true);
        int sink=reader("/dev/input/event0",sinkName,false);
        down(0,130,400); down(7,910,1800); probe(sink,129,130);
        absEvent(fixture,SLOT,0); absEvent(fixture,X,660); probe(sink,129,660);
        up(7); probe(sink,1,660);
        up(0); probe(sink,0,0);
        close(sink);
        puts("PASS E8.7 Type B -> Type A two fingers, move, partial lift, release");
    }
    Converter real={};
    int ready=open("/data/e84/nav.ready",O_WRONLY|O_CREAT|O_NOFOLLOW,0600);
    if (ready>=0) close(ready);
    indicate(nav::None);
    puts("touch ready");
    for (;;) {
        pollfd p={raw,POLLIN,0};
        int n=poll(&p,1,trial?60:-1);
        if (n<0 && errno==EINTR) continue;
        check(n>=0 && !(p.revents&(POLLERR|POLLHUP|POLLNVAL)),"touch disconnected");
        if (n) {
            unsigned count=real.downs+real.ups;
            real.receive(raw);
            if (count!=real.downs+real.ups)
                printf("physical frames=%u down=%u up=%u\n",real.frames,real.downs,real.ups);
        }
        if (trial && !real.active() && unlink("/run/e87-tap")==0) {
            int y=nav::Content-96;
            down(0,540,y); deliver(); usleep(85000); up(0); deliver();
            printf("fixture tap x=540 y=%d source=B frames=%u\n",y,test.frames);
        }
        if (vm && !access("/bin/e88-keys",F_OK)) {
            const char *buttons[]={"home","menu","back"};
            int x[]={540,900,180};
            for (int i=0;i<3;i++) {
                char trigger[64];
                snprintf(trigger,sizeof(trigger),"/run/e88-%s",buttons[i]);
                if (unlink(trigger)!=0) continue;
                down(0,x[i],nav::Content+nav::BarHeight/2); deliver(); usleep(85000); up(0); deliver();
                printf("fixture %s x=%d y=%d\n",buttons[i],x[i],nav::Content+nav::BarHeight/2);
            }
        }
    }
}
