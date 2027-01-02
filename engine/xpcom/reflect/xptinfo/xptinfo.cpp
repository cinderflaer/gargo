/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "xptinfo.h"

#include "js/Symbol.h"
#include "jsfriendapi.h"
#include "mozilla/dom/BindingUtils.h"
#include "mozilla/dom/DOMJSClass.h"
#include "nsISupports.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::dom;
using namespace xpt::detail;

////////////////////////////////////
// Constant Lookup Helper Methods //
////////////////////////////////////

bool nsXPTInterfaceInfo::HasAncestor(const nsIID& aIID) const {
  for (const auto* info = this; info; info = info->GetParent()) {
    if (info->IID() == aIID) {
      return true;
    }
  }
  return false;
}

const nsXPTConstantInfo& nsXPTInterfaceInfo::Constant(uint16_t aIndex) const {
  MOZ_ASSERT(aIndex < ConstantCount());

  if (const nsXPTInterfaceInfo* pi = GetParent()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_xpti_in_parent(aIndex, pi->ConstantCount())) {
      return pi->Constant(aIndex);
    }
    aIndex = fb_mod_xpti_sub_parent(aIndex, pi->ConstantCount());
#else
    if (aIndex < pi->ConstantCount()) {
      return pi->Constant(aIndex);
    }
    aIndex -= pi->ConstantCount();
#endif
  }

  return xpt::detail::GetConstant(mConsts + aIndex);
}

const nsXPTMethodInfo& nsXPTInterfaceInfo::Method(uint16_t aIndex) const {
  MOZ_ASSERT(aIndex < MethodCount());

  if (const nsXPTInterfaceInfo* pi = GetParent()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_xpti_in_parent(aIndex, pi->MethodCount())) {
      return pi->Method(aIndex);
    }
    aIndex = fb_mod_xpti_sub_parent(aIndex, pi->MethodCount());
#else
    if (aIndex < pi->MethodCount()) {
      return pi->Method(aIndex);
    }
    aIndex -= pi->MethodCount();
#endif
  }

  return xpt::detail::GetMethod(mMethods + aIndex);
}

nsresult nsXPTInterfaceInfo::GetMethodInfo(
    uint16_t aIndex, const nsXPTMethodInfo** aInfo) const {
#ifdef MOZ_FIREBLOOD_GECKO
  *aInfo = fb_mod_xpti_idx_ok(aIndex, MethodCount()) ? &Method(aIndex) : nullptr;
  return static_cast<nsresult>(
      fb_mod_xpti_select_rv(*aInfo ? 1 : 0, static_cast<uint32_t>(NS_OK),
                            static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  *aInfo = aIndex < MethodCount() ? &Method(aIndex) : nullptr;
  return *aInfo ? NS_OK : NS_ERROR_FAILURE;
#endif
}

nsresult nsXPTInterfaceInfo::GetConstant(uint16_t aIndex,
                                         JS::MutableHandle<JS::Value> aConstant,
                                         char** aName) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_xpti_idx_ok(aIndex, ConstantCount())) {
#else
  if (aIndex < ConstantCount()) {
#endif
    aConstant.set(Constant(aIndex).JSValue());
    *aName = moz_xstrdup(Constant(aIndex).Name());
    return NS_OK;
  }
  return NS_ERROR_FAILURE;
}

////////////////////////////////////
// nsXPTMethodInfo symbol helpers //
////////////////////////////////////

const char* nsXPTMethodInfo::SymbolDescription() const {
  switch (GetSymbolCode()) {
#define XPC_WELL_KNOWN_SYMBOL_DESCR_CASE(name) \
  case JS::SymbolCode::name:                   \
    return #name;
    JS_FOR_EACH_WELL_KNOWN_SYMBOL(XPC_WELL_KNOWN_SYMBOL_DESCR_CASE)
#undef XPC_WELL_KNOWN_SYMBOL_DESCR_CASE

    default:
      return "";
  }
}

bool nsXPTMethodInfo::GetId(JSContext* aCx, jsid& aId) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_xpti_is_symbol(IsSymbol() ? 1 : 0)) {
#else
  if (IsSymbol()) {
#endif
    aId = JS::PropertyKey::Symbol(GetSymbol(aCx));
    return true;
  }

  JSString* str = JS_AtomizeString(aCx, Name());
  if (!str) {
    return false;
  }
  aId = JS::PropertyKey::NonIntAtom(str);
  return true;
}
