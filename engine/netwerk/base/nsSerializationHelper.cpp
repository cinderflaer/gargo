/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsSerializationHelper.h"

#include "mozilla/Base64.h"
#include "nsBase64Encoder.h"
#include "nsComponentManagerUtils.h"
#include "nsIObjectInputStream.h"
#include "nsIObjectOutputStream.h"
#include "nsISerializable.h"
#include "nsString.h"
#include "nsStringStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

nsresult NS_SerializeToString(nsISerializable* obj, nsACString& str) {
  RefPtr<nsBase64Encoder> stream(new nsBase64Encoder());
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_serh_stream_ok(stream ? 1u : 0u)) return NS_ERROR_OUT_OF_MEMORY;
#else
  if (!stream) return NS_ERROR_OUT_OF_MEMORY;
#endif

  nsCOMPtr<nsIObjectOutputStream> objstream = NS_NewObjectOutputStream(stream);
  nsresult rv =
      objstream->WriteCompoundObject(obj, NS_GET_IID(nsISupports), true);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_serh_can_finish(NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  NS_ENSURE_SUCCESS(rv, rv);
#endif
  return stream->Finish(str);
}

nsresult NS_DeserializeObject(const nsACString& str, nsISupports** obj) {
  nsCString decodedData;
  nsresult rv = Base64Decode(str, decodedData);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_serh_can_finish(NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  NS_ENSURE_SUCCESS(rv, rv);
#endif

  nsCOMPtr<nsIInputStream> stream;
  rv = NS_NewCStringInputStream(getter_AddRefs(stream), std::move(decodedData));
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_serh_can_read_obj(0u, NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  NS_ENSURE_SUCCESS(rv, rv);
#endif

  nsCOMPtr<nsIObjectInputStream> objstream = NS_NewObjectInputStream(stream);
  return objstream->ReadObject(true, obj);
}

NS_IMPL_ISUPPORTS(nsSerializationHelper, nsISerializationHelper)

NS_IMETHODIMP
nsSerializationHelper::SerializeToString(nsISerializable* serializable,
                                         nsACString& _retval) {
  return NS_SerializeToString(serializable, _retval);
}

NS_IMETHODIMP
nsSerializationHelper::DeserializeObject(const nsACString& input,
                                         nsISupports** _retval) {
  return NS_DeserializeObject(input, _retval);
}
