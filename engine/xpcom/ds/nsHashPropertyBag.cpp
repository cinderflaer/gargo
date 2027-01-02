/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHashPropertyBag.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include <utility>

#include "mozilla/SimpleEnumerator.h"
#include "nsArray.h"
#include "nsArrayEnumerator.h"
#include "nsIProperty.h"
#include "nsIVariant.h"
#include "nsThreadUtils.h"
#include "nsVariant.h"

using mozilla::MakeRefPtr;
using mozilla::SimpleEnumerator;

extern "C" {

// This function uses C linkage because it's exposed to Rust to support the
// `HashPropertyBag` wrapper in the `storage_variant` crate.
void NS_NewHashPropertyBag(nsIWritablePropertyBag** aBag) {
  MakeRefPtr<nsHashPropertyBag>().forget(aBag);
}

}  // extern "C"

/*
 * nsHashPropertyBagBase implementation.
 */

NS_IMETHODIMP
nsHashPropertyBagBase::HasKey(const nsAString& aName, bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aResult = fb_xpcom_hpb4_has_key(mPropertyHash.Get(aName, nullptr) ? 1u : 0u) != 0u;
#else
  *aResult = mPropertyHash.Get(aName, nullptr);
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsHashPropertyBagBase::Get(const nsAString& aName, nsIVariant** aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_get_missed(mPropertyHash.Get(aName, aResult) ? 1u : 0u) !=
      0u) {
#else
  if (!mPropertyHash.Get(aName, aResult)) {
#endif
    *aResult = nullptr;
  }

  return NS_OK;
}

NS_IMETHODIMP
nsHashPropertyBagBase::GetProperty(const nsAString& aName,
                                   nsIVariant** aResult) {
  bool isFound = mPropertyHash.Get(aName, aResult);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_pbag_found_rv(
      isFound ? 1u : 0u, static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  if (!isFound) {
    return NS_ERROR_FAILURE;
  }

  return NS_OK;
#endif
}

NS_IMETHODIMP
nsHashPropertyBagBase::SetProperty(const nsAString& aName, nsIVariant* aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_pbag_is_valid_val(aValue ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aValue)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  mPropertyHash.InsertOrUpdate(aName, aValue);

#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_hpb4_set_ok());
#else
  return NS_OK;
#endif
}

NS_IMETHODIMP
nsHashPropertyBagBase::DeleteProperty(const nsAString& aName) {
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_pbag_delete_rv(
      mPropertyHash.Remove(aName) ? 1u : 0u,
      static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  return mPropertyHash.Remove(aName) ? NS_OK : NS_ERROR_FAILURE;
#endif
}

//
// nsSimpleProperty class and impl; used for GetEnumerator
//

class nsSimpleProperty final : public nsIProperty {
  ~nsSimpleProperty() = default;

 public:
  nsSimpleProperty(const nsAString& aName, nsIVariant* aValue)
      : mName(aName), mValue(aValue) {}

  NS_DECL_ISUPPORTS
  NS_DECL_NSIPROPERTY
 protected:
  nsString mName;
  nsCOMPtr<nsIVariant> mValue;
};

NS_IMPL_ISUPPORTS(nsSimpleProperty, nsIProperty)

NS_IMETHODIMP
nsSimpleProperty::GetName(nsAString& aName) {
  aName.Assign(mName);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_hpb4_get_name_ok());
#else
  return NS_OK;
#endif
}

NS_IMETHODIMP
nsSimpleProperty::GetValue(nsIVariant** aValue) {
  NS_IF_ADDREF(*aValue = mValue);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_hpb4_get_val_ok());
#else
  return NS_OK;
#endif
}

// end nsSimpleProperty

NS_IMETHODIMP
nsHashPropertyBagBase::GetEnumerator(nsISimpleEnumerator** aResult) {
  nsCOMPtr<nsIMutableArray> propertyArray = nsArray::Create();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_has_array(propertyArray ? 1u : 0u) == 0u) {
#else
  if (!propertyArray) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  for (auto iter = mPropertyHash.Iter();
       fb_xpcom_hpb4_iter_not_done(iter.Done() ? 1u : 0u) != 0u; iter.Next()) {
#else
  for (auto iter = mPropertyHash.Iter(); !iter.Done(); iter.Next()) {
#endif
    const nsAString& key = iter.Key();
    nsIVariant* data = iter.UserData();
    nsSimpleProperty* sprop = new nsSimpleProperty(key, data);
    propertyArray->AppendElement(sprop);
  }

  return NS_NewArrayEnumerator(aResult, propertyArray, NS_GET_IID(nsIProperty));
}

#ifdef MOZ_FIREBLOOD_GECKO
#  define IMPL_GETSETPROPERTY_AS(Name, Type)                        \
    NS_IMETHODIMP                                                   \
    nsHashPropertyBagBase::GetPropertyAs##Name(const nsAString& prop, \
                                               Type* _retval) {     \
      nsIVariant* v = mPropertyHash.GetWeak(prop);                  \
      if (fb_xpcom_hpb4_has_i32_var(v ? 1u : 0u) == 0u)             \
        return NS_ERROR_NOT_AVAILABLE;                              \
      return v->GetAs##Name(_retval);                               \
    }                                                               \
                                                                    \
    NS_IMETHODIMP                                                   \
    nsHashPropertyBagBase::SetPropertyAs##Name(const nsAString& prop, \
                                               Type value) {        \
      nsCOMPtr<nsIWritableVariant> var = new nsVariant();           \
      var->SetAs##Name(value);                                      \
      return static_cast<nsresult>(                                 \
          fb_xpcom_hpb4_set_as_ok(static_cast<uint32_t>(            \
              SetProperty(prop, var))));                            \
    }
#else
#  define IMPL_GETSETPROPERTY_AS(Name, Type)                        \
    NS_IMETHODIMP                                                   \
    nsHashPropertyBagBase::GetPropertyAs##Name(const nsAString& prop, \
                                               Type* _retval) {     \
      nsIVariant* v = mPropertyHash.GetWeak(prop);                  \
      if (!v) return NS_ERROR_NOT_AVAILABLE;                        \
      return v->GetAs##Name(_retval);                               \
    }                                                               \
                                                                    \
    NS_IMETHODIMP                                                   \
    nsHashPropertyBagBase::SetPropertyAs##Name(const nsAString& prop, \
                                               Type value) {        \
      nsCOMPtr<nsIWritableVariant> var = new nsVariant();           \
      var->SetAs##Name(value);                                      \
      return SetProperty(prop, var);                                \
    }
#endif

IMPL_GETSETPROPERTY_AS(Int32, int32_t)
IMPL_GETSETPROPERTY_AS(Uint32, uint32_t)
IMPL_GETSETPROPERTY_AS(Int64, int64_t)
IMPL_GETSETPROPERTY_AS(Uint64, uint64_t)
IMPL_GETSETPROPERTY_AS(Double, double)
IMPL_GETSETPROPERTY_AS(Bool, bool)

NS_IMETHODIMP
nsHashPropertyBagBase::GetPropertyAsAString(const nsAString& aProp,
                                            nsAString& aResult) {
  nsIVariant* v = mPropertyHash.GetWeak(aProp);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_is_astring_miss(v ? 1u : 0u) != 0u) {
#else
  if (!v) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return v->GetAsAString(aResult);
}

NS_IMETHODIMP
nsHashPropertyBagBase::GetPropertyAsACString(const nsAString& aProp,
                                             nsACString& aResult) {
  nsIVariant* v = mPropertyHash.GetWeak(aProp);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hpb4_has_cstr_var(v ? 1u : 0u) == 0u) {
#else
  if (!v) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return v->GetAsACString(aResult);
}

NS_IMETHODIMP
nsHashPropertyBagBase::GetPropertyAsAUTF8String(const nsAString& aProp,
                                                nsACString& aResult) {
  nsIVariant* v = mPropertyHash.GetWeak(aProp);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_is_utf8_miss(v ? 1u : 0u) != 0u) {
#else
  if (!v) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return v->GetAsAUTF8String(aResult);
}

NS_IMETHODIMP
nsHashPropertyBagBase::GetPropertyAsInterface(const nsAString& aProp,
                                              const nsIID& aIID,
                                              void** aResult) {
  nsIVariant* v = mPropertyHash.GetWeak(aProp);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_has_var(v ? 1u : 0u) == 0u) {
#else
  if (!v) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  nsCOMPtr<nsISupports> val;
  nsresult rv = v->GetAsISupports(getter_AddRefs(val));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_failed_rv(NS_FAILED(rv) ? 1u : 0u) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_has_val(val ? 1u : 0u) == 0u) {
#else
  if (!val) {
#endif
    // We have a value, but it's null
    *aResult = nullptr;
    return NS_OK;
  }
  return val->QueryInterface(aIID, aResult);
}

NS_IMETHODIMP
nsHashPropertyBagBase::SetPropertyAsAString(const nsAString& aProp,
                                            const nsAString& aValue) {
  nsCOMPtr<nsIWritableVariant> var = new nsVariant();
  var->SetAsAString(aValue);
  return SetProperty(aProp, var);
}

NS_IMETHODIMP
nsHashPropertyBagBase::SetPropertyAsACString(const nsAString& aProp,
                                             const nsACString& aValue) {
  nsCOMPtr<nsIWritableVariant> var = new nsVariant();
  var->SetAsACString(aValue);
  return SetProperty(aProp, var);
}

NS_IMETHODIMP
nsHashPropertyBagBase::SetPropertyAsAUTF8String(const nsAString& aProp,
                                                const nsACString& aValue) {
  nsCOMPtr<nsIWritableVariant> var = new nsVariant();
  var->SetAsAUTF8String(aValue);
  return SetProperty(aProp, var);
}

NS_IMETHODIMP
nsHashPropertyBagBase::SetPropertyAsInterface(const nsAString& aProp,
                                              nsISupports* aValue) {
  nsCOMPtr<nsIWritableVariant> var = new nsVariant();
  var->SetAsISupports(aValue);
  return SetProperty(aProp, var);
}

void nsHashPropertyBagBase::CopyFrom(const nsHashPropertyBagBase* aOther) {
  for (const auto& entry : aOther->mPropertyHash) {
    SetProperty(entry.GetKey(), entry.GetRawPtr());
  }
}

void nsHashPropertyBagBase::CopyFrom(nsIPropertyBag* aOther) {
  CopyFrom(this, aOther);
}

/* static */ void nsHashPropertyBagBase::CopyFrom(nsIWritablePropertyBag* aTo,
                                                  nsIPropertyBag* aFrom) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag_copy_ready(aTo ? 1u : 0u, aFrom ? 1u : 0u) != 0u) {
#else
  if (aTo && aFrom) {
#endif
    nsCOMPtr<nsISimpleEnumerator> enumerator;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_pbag2_enum_ok(
            NS_SUCCEEDED(aFrom->GetEnumerator(getter_AddRefs(enumerator)))
                ? 1u
                : 0u) != 0u) {
#else
    if (NS_SUCCEEDED(aFrom->GetEnumerator(getter_AddRefs(enumerator)))) {
#endif
      for (auto& property : SimpleEnumerator<nsIProperty>(enumerator)) {
        nsString name;
        nsCOMPtr<nsIVariant> value;
        (void)NS_WARN_IF(NS_FAILED(property->GetName(name)));
        (void)NS_WARN_IF(NS_FAILED(property->GetValue(getter_AddRefs(value))));
#ifdef MOZ_FIREBLOOD_GECKO
        (void)NS_WARN_IF(fb_xpcom_hpb4_copy_warn_fail(static_cast<uint32_t>(
                             aTo->SetProperty(std::move(name), value))) != 0u);
#else
        (void)NS_WARN_IF(NS_FAILED(aTo->SetProperty(std::move(name), value)));
#endif
      }
    } else {
      NS_WARNING("Unable to copy nsIPropertyBag");
    }
  }
}

nsresult nsGetProperty::operator()(const nsIID& aIID,
                                   void** aInstancePtr) const {
  nsresult rv;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_has_prop_bag(mPropBag ? 1u : 0u) != 0u) {
#else
  if (mPropBag) {
#endif
    rv = mPropBag->GetPropertyAsInterface(mPropName, aIID, aInstancePtr);
  } else {
    rv = NS_ERROR_NULL_POINTER;
    *aInstancePtr = nullptr;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag2_has_err_ptr(mErrorPtr ? 1u : 0u) != 0u) {
#else
  if (mErrorPtr) {
#endif
    *mErrorPtr = rv;
  }
  return rv;
}

/*
 * nsHashPropertyBag implementation.
 */

NS_IMPL_ADDREF(nsHashPropertyBag)
NS_IMPL_RELEASE(nsHashPropertyBag)

NS_INTERFACE_MAP_BEGIN(nsHashPropertyBag)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsIPropertyBag, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY(nsIPropertyBag2)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag2)
NS_INTERFACE_MAP_END

/*
 * We need to ensure that the hashtable is destroyed on the main thread, as
 * the nsIVariant values are main-thread only objects.
 */
class ProxyHashtableDestructor final : public mozilla::Runnable {
 public:
  using HashtableType = nsInterfaceHashtable<nsStringHashKey, nsIVariant>;
  explicit ProxyHashtableDestructor(HashtableType&& aTable)
      : mozilla::Runnable("ProxyHashtableDestructor"),
        mPropertyHash(std::move(aTable)) {}

  NS_IMETHODIMP
  Run() override {
    MOZ_ASSERT(NS_IsMainThread());
    HashtableType table(std::move(mPropertyHash));
#ifdef MOZ_FIREBLOOD_GECKO
    return static_cast<nsresult>(fb_xpcom_hpb4_run_ok());
#else
    return NS_OK;
#endif
  }

 private:
  HashtableType mPropertyHash;
};

nsHashPropertyBag::~nsHashPropertyBag() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pbag_need_main_dtor(NS_IsMainThread() ? 1u : 0u) != 0u) {
#else
  if (!NS_IsMainThread()) {
#endif
    RefPtr runnable =
        MakeRefPtr<ProxyHashtableDestructor>(std::move(mPropertyHash));
    MOZ_ALWAYS_SUCCEEDS(NS_DispatchToMainThread(runnable));
  }
}

/*
 * nsHashPropertyBagOMT implementation
 */
NS_IMPL_ADDREF(nsHashPropertyBagOMT)
NS_IMPL_RELEASE(nsHashPropertyBagOMT)

NS_INTERFACE_MAP_BEGIN(nsHashPropertyBagOMT)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsIPropertyBag, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY(nsIPropertyBag2)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag2)
NS_INTERFACE_MAP_END

nsHashPropertyBagOMT::nsHashPropertyBagOMT() {
  // nsHashPropertyBagOMT is supposed to be used off-main thread. If you need a
  // single threaded property bag on the main thread, you should consider using
  // nsHashPropertyBagCC instead, to prevent leaks.
  MOZ_ASSERT(!NS_IsMainThread());
}

/*
 * nsHashPropertyBagCC implementation.
 */

NS_IMPL_CYCLE_COLLECTION(nsHashPropertyBagCC, mPropertyHash)

NS_IMPL_CYCLE_COLLECTING_ADDREF(nsHashPropertyBagCC)
NS_IMPL_CYCLE_COLLECTING_RELEASE(nsHashPropertyBagCC)

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(nsHashPropertyBagCC)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsIPropertyBag, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWritablePropertyBag)
  NS_INTERFACE_MAP_ENTRY(nsIPropertyBag2)
  NS_INTERFACE_MAP_ENTRY(nsIWritablePropertyBag2)
NS_INTERFACE_MAP_END
