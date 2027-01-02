/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WebSocketFrame.h"

#include "ErrorList.h"
#include "MainThreadUtils.h"
#include "chrome/common/ipc_message_utils.h"
#include "ipc/IPCMessageUtilsSpecializations.h"
#include "mozilla/Assertions.h"
#include "nsDOMNavigationTiming.h"
#include "nsSocketTransportService2.h"
#include "nscore.h"
#include "prtime.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

NS_INTERFACE_MAP_BEGIN(WebSocketFrame)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWebSocketFrame)
  NS_INTERFACE_MAP_ENTRY(nsIWebSocketFrame)
NS_INTERFACE_MAP_END

NS_IMPL_ADDREF(WebSocketFrame)
NS_IMPL_RELEASE(WebSocketFrame)

WebSocketFrame::WebSocketFrame(const WebSocketFrameData& aData)
    : mData(aData) {}

WebSocketFrame::WebSocketFrame(bool aFinBit, bool aRsvBit1, bool aRsvBit2,
                               bool aRsvBit3, uint8_t aOpCode, bool aMaskBit,
                               uint32_t aMask, const nsCString& aPayload)
    : mData(PR_Now(), aFinBit, aRsvBit1, aRsvBit2, aRsvBit3, aOpCode, aMaskBit,
            aMask, aPayload) {
  mData.mTimeStamp = PR_Now();
}

#ifdef MOZ_FIREBLOOD_GECKO
#  define WSF_GETTER(method, value, type)                        \
    NS_IMETHODIMP                                                \
    WebSocketFrame::method(type* aValue) {                       \
      MOZ_ASSERT(NS_IsMainThread());                             \
      if (fb_net_wsf_null_out(aValue ? 1u : 0u) != 0) {          \
        return NS_ERROR_FAILURE;                                 \
      }                                                          \
      *aValue = value;                                           \
      return NS_OK;                                              \
    }
#else
#  define WSF_GETTER(method, value, type)  \
    NS_IMETHODIMP                          \
    WebSocketFrame::method(type* aValue) { \
      MOZ_ASSERT(NS_IsMainThread());       \
      if (!aValue) {                       \
        return NS_ERROR_FAILURE;           \
      }                                    \
      *aValue = value;                     \
      return NS_OK;                        \
    }
#endif

WSF_GETTER(GetTimeStamp, mData.mTimeStamp, DOMHighResTimeStamp);
WSF_GETTER(GetFinBit, mData.mFinBit, bool);
WSF_GETTER(GetRsvBit1, mData.mRsvBit1, bool);
WSF_GETTER(GetRsvBit2, mData.mRsvBit2, bool);
WSF_GETTER(GetRsvBit3, mData.mRsvBit3, bool);
WSF_GETTER(GetOpCode, mData.mOpCode, uint16_t);
WSF_GETTER(GetMaskBit, mData.mMaskBit, bool);
WSF_GETTER(GetMask, mData.mMask, uint32_t);

#undef WSF_GETTER

NS_IMETHODIMP
WebSocketFrame::GetPayload(nsACString& aValue) {
  MOZ_ASSERT(NS_IsMainThread());
  aValue = mData.mPayload;
  return NS_OK;
}

WebSocketFrameData::WebSocketFrameData()
    : mFinBit(false),
      mRsvBit1(false),
      mRsvBit2(false),
      mRsvBit3(false),
      mMaskBit(false) {}

WebSocketFrameData::WebSocketFrameData(DOMHighResTimeStamp aTimeStamp,
                                       bool aFinBit, bool aRsvBit1,
                                       bool aRsvBit2, bool aRsvBit3,
                                       uint8_t aOpCode, bool aMaskBit,
                                       uint32_t aMask,
                                       const nsCString& aPayload)
    : mTimeStamp(aTimeStamp),
      mFinBit(aFinBit),
      mRsvBit1(aRsvBit1),
      mRsvBit2(aRsvBit2),
      mRsvBit3(aRsvBit3),
      mMaskBit(aMaskBit),
      mOpCode(aOpCode),
      mMask(aMask),
      mPayload(aPayload) {}

void WebSocketFrameData::WriteIPCParams(IPC::MessageWriter* aWriter) const {
  WriteParam(aWriter, mTimeStamp);
  WriteParam(aWriter, mFinBit);
  WriteParam(aWriter, mRsvBit1);
  WriteParam(aWriter, mRsvBit2);
  WriteParam(aWriter, mRsvBit3);
  WriteParam(aWriter, mMaskBit);
  WriteParam(aWriter, mOpCode);
  WriteParam(aWriter, mMask);
  WriteParam(aWriter, mPayload);
}

bool WebSocketFrameData::ReadIPCParams(IPC::MessageReader* aReader) {
#ifdef MOZ_FIREBLOOD_GECKO
  const bool tsOk = ReadParam(aReader, &mTimeStamp);
  bool fin = false, rsv1 = false, rsv2 = false, rsv3 = false, maskBit = false;
  const bool finOk = tsOk && ReadParam(aReader, &fin);
  const bool rsv1Ok = finOk && ReadParam(aReader, &rsv1);
  const bool rsv2Ok = rsv1Ok && ReadParam(aReader, &rsv2);
  const bool rsv3Ok = rsv2Ok && ReadParam(aReader, &rsv3);
  const bool maskBitOk = rsv3Ok && ReadParam(aReader, &maskBit);
  if (fb_net_wsf_ipc_read_ok(tsOk ? 1u : 0u, finOk ? 1u : 0u,
                             rsv1Ok ? 1u : 0u, rsv2Ok ? 1u : 0u,
                             rsv3Ok ? 1u : 0u, maskBitOk ? 1u : 0u) == 0) {
    return false;
  }
  mFinBit = fin;
  mRsvBit1 = rsv1;
  mRsvBit2 = rsv2;
  mRsvBit3 = rsv3;
  mMaskBit = maskBit;
  const bool opOk = ReadParam(aReader, &mOpCode);
  const bool maskOk = opOk && ReadParam(aReader, &mMask);
  const bool payloadOk = maskOk && ReadParam(aReader, &mPayload);
  return fb_net_wsf_ipc_tail_ok(opOk ? 1u : 0u, maskOk ? 1u : 0u,
                                payloadOk ? 1u : 0u) != 0;
#else
  if (!ReadParam(aReader, &mTimeStamp)) {
    return false;
  }

#define ReadParamHelper(x)           \
  {                                  \
    bool bit;                        \
    if (!ReadParam(aReader, &bit)) { \
      return false;                  \
    }                                \
    (x) = bit;                       \
  }

  ReadParamHelper(mFinBit);
  ReadParamHelper(mRsvBit1);
  ReadParamHelper(mRsvBit2);
  ReadParamHelper(mRsvBit3);
  ReadParamHelper(mMaskBit);

#undef ReadParamHelper

  return ReadParam(aReader, &mOpCode) && ReadParam(aReader, &mMask) &&
         ReadParam(aReader, &mPayload);
#endif
}

}  // namespace net
}  // namespace mozilla
