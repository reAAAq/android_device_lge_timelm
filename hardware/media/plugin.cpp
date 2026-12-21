// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "TimelmVenus"
#include <utils/Log.h>
#include <errno.h>
#include <media/hardware/OMXPluginBase.h>
#include <media/stagefright/MediaDefs.h>
#include <utils/String8.h>
#include <utils/Vector.h>
#include "SoftVideoDecoderOMXComponent.h"
#include "decoder.h"

android::SoftOMXComponent *createTimelmEncoder(
        const char *, const OMX_CALLBACKTYPE *, OMX_PTR, OMX_COMPONENTTYPE **);

namespace android {

static const char kEncoder[] = "OMX.timelm.video.encoder.avc";

static const char kName[] = "OMX.timelm.video.decoder.avc";
static const char kRole[] = "video_decoder.avc";
static const CodecProfileLevel kProfiles[] = {
    { OMX_VIDEO_AVCProfileBaseline, OMX_VIDEO_AVCLevel31 },
    { OMX_VIDEO_AVCProfileBaseline, OMX_VIDEO_AVCLevel4 },
};

// Use the platform's OMX port and message loop. Only the decode session and
// NV12 to planar output conversion are specific to the Kona video driver.
class Venus : public SoftVideoDecoderOMXComponent {
    decoder *session;
    bool draining, done;
public:
    Venus(const OMX_CALLBACKTYPE *cb, OMX_PTR data, OMX_COMPONENTTYPE **component)
        : SoftVideoDecoderOMXComponent(kName, kRole, OMX_VIDEO_CodingAVC,
              kProfiles, ARRAY_SIZE(kProfiles), 320, 240, cb, data, component),
          session(NULL), draining(false), done(false) {
        initPorts(6, 1024*1024, 4, MEDIA_MIMETYPE_VIDEO_AVC);
    }
    ~Venus() { venus_close(session); }
protected:
    void resetSession() {
        venus_close(session);
        session=NULL;
        draining=done=false;
    }
    virtual void onPortFlushCompleted(OMX_U32 port) {
        if (port==kInputPortIndex) resetSession();
    }
    virtual void onReset() {
        resetSession();
        SoftVideoDecoderOMXComponent::onReset();
    }
    virtual OMX_ERRORTYPE internalSetParameter(OMX_INDEXTYPE index, const OMX_PTR params) {
        if (index==OMX_IndexParamPortDefinition) {
            OMX_PARAM_PORTDEFINITIONTYPE *def=(OMX_PARAM_PORTDEFINITIONTYPE *)params;
            if (!def || def->nSize<sizeof(*def) || def->nPortIndex>1)
                return OMX_ErrorBadParameter;
            if (def->nPortIndex==kInputPortIndex) {
                unsigned w=def->format.video.nFrameWidth, h=def->format.video.nFrameHeight;
                if (!w || !h || w>1920 || h>1080 || ((w|h)&1)) return OMX_ErrorUnsupportedSetting;
                if (w!=mWidth || h!=mHeight) {
                    if (session) return OMX_ErrorInvalidState;
                    mWidth=w;
                    mHeight=h;
                    updatePortDefinitions();
                }
            }
            const OMX_PARAM_PORTDEFINITIONTYPE &port=editPortInfo(def->nPortIndex)->mDef;
            if (def->nBufferSize<port.nBufferSize || def->nBufferCountActual<port.nBufferCountMin)
                return OMX_ErrorBadParameter;
        }
        return SoftVideoDecoderOMXComponent::internalSetParameter(index,params);
    }
    void fail(const char *stage) {
        ALOGE("%s failed at %ux%u (errno %d)", stage, mWidth, mHeight, errno);
        resetSession();
        done=true;
        notify(OMX_EventError,OMX_ErrorHardware,0,NULL);
    }
    virtual void onQueueFilled(OMX_U32) {
        List<BufferInfo *> &in=getPortQueue(kInputPortIndex);
        List<BufferInfo *> &out=getPortQueue(kOutputPortIndex);
        if (done || out.empty() || (!session && in.empty())) return;
        if (!session) session=venus_open(mWidth,mHeight);
        if (!session) return fail("open");
        unsigned stalls=0;
        while (!done && !out.empty()) {
            BufferInfo *o=*out.begin();
            OMX_BUFFERHEADERTYPE *dst=o->mHeader;
            int64_t us=0;
            int eos=0;
            int received=venus_read(session,dst->pBuffer,dst->nAllocLen,&us,&eos);
            if (received<0) return fail("receive");
            if (received) {
                stalls=0;
                dst->nOffset=0;
                dst->nFilledLen=received==2 ? 0 : mWidth*mHeight*3/2;
                dst->nTimeStamp=us;
                dst->nFlags=OMX_BUFFERFLAG_ENDOFFRAME | (eos ? OMX_BUFFERFLAG_EOS : 0);
                out.erase(out.begin());
                o->mOwnedByUs=false;
                done=eos;
                notifyFillBufferDone(dst);
                continue;
            }
            if (!draining) {
                if (in.empty()) break;
                BufferInfo *i=*in.begin();
                OMX_BUFFERHEADERTYPE *src=i->mHeader;
                if (src->nOffset>src->nAllocLen || src->nFilledLen>src->nAllocLen-src->nOffset)
                    return fail("input bounds");
                bool last=(src->nFlags&OMX_BUFFERFLAG_EOS)!=0;
                int sent=1;
                if (src->nFilledLen || last)
                    sent=venus_send(session,src->pBuffer+src->nOffset,src->nFilledLen,
                        src->nTimeStamp,!!(src->nFlags&OMX_BUFFERFLAG_CODECCONFIG),last);
                if (sent<0) return fail("send");
                if (sent) {
                    stalls=0;
                    draining=last;
                    in.erase(in.begin());
                    i->mOwnedByUs=false;
                    notifyEmptyBufferDone(src);
                    continue;
                }
            }
            // Bound the wait for a driver event so flush and shutdown can run.
            if (++stalls>4 || venus_wait(session,!draining)) return fail("poll");
        }
    }
};

class TimelmPlugin : public OMXPluginBase {
public:
    virtual OMX_ERRORTYPE makeComponentInstance(const char *name, const OMX_CALLBACKTYPE *cb,
                                                OMX_PTR data, OMX_COMPONENTTYPE **component) {
        SoftOMXComponent *codec;
        if (!strcmp(name,kEncoder)) codec=createTimelmEncoder(name,cb,data,component);
        else if (!strcmp(name,kName)) codec=new Venus(cb,data,component);
        else return OMX_ErrorInvalidComponentName;
        codec->incStrong(this);
        return OMX_ErrorNone;
    }
    virtual OMX_ERRORTYPE destroyComponentInstance(OMX_COMPONENTTYPE *component) {
        SoftOMXComponent *codec=static_cast<SoftOMXComponent *>(component->pComponentPrivate);
        codec->prepareForDestruction();
        codec->decStrong(this);
        return OMX_ErrorNone;
    }
    virtual OMX_ERRORTYPE enumerateComponents(OMX_STRING name, size_t size, OMX_U32 index) {
        if (index>1) return OMX_ErrorNoMore;
        const char *value=index ? kEncoder : kName;
        if (size<=strlen(value)) return OMX_ErrorBadParameter;
        strcpy(name,value);
        return OMX_ErrorNone;
    }
    virtual OMX_ERRORTYPE getRolesOfComponent(const char *name, Vector<String8> *roles) {
        if (strcmp(name,kName) && strcmp(name,kEncoder)) return OMX_ErrorInvalidComponentName;
        roles->clear();
        roles->push(String8(!strcmp(name,kEncoder) ? "video_encoder.avc" : kRole));
        return OMX_ErrorNone;
    }
};
extern "C" OMXPluginBase *createOMXPlugin() { return new TimelmPlugin; }
}
