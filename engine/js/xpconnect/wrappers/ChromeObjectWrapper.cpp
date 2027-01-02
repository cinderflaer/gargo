/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ChromeObjectWrapper.h"

#include "AccessCheck.h"
#include "jsapi.h"
#include "nsXULAppAPI.h"
#include "WrapperFactory.h"
#include "xpcprivate.h"

#include "js/Wrapper.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace JS;

namespace xpc {

const ChromeObjectWrapper ChromeObjectWrapper::singleton;

bool ChromeObjectWrapper::defineProperty(JSContext* cx, HandleObject wrapper,
                                         HandleId id,
                                         Handle<PropertyDescriptor> desc,
                                         ObjectOpResult& result) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_mod_cow_can_pass(
          desc.hasValue() ? 1 : 0,
          (!desc.hasValue() ||
           AccessCheck::checkPassToPrivilegedCode(cx, wrapper, desc.value()))
              ? 1
              : 0)) {
#else
  if (desc.hasValue() &&
      !AccessCheck::checkPassToPrivilegedCode(cx, wrapper, desc.value())) {
#endif
    return false;
  }
  return ChromeObjectWrapperBase::defineProperty(cx, wrapper, id, desc, result);
}

bool ChromeObjectWrapper::set(JSContext* cx, HandleObject wrapper, HandleId id,
                              HandleValue v, HandleValue receiver,
                              ObjectOpResult& result) const {
  if (!AccessCheck::checkPassToPrivilegedCode(cx, wrapper, v)) {
    return false;
  }
  return ChromeObjectWrapperBase::set(cx, wrapper, id, v, receiver, result);
}

}  // namespace xpc
