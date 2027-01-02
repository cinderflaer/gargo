/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// nsWeakReference.cpp

#include "nsWeakReference.h"

#include "nsCOMPtr.h"
#include "nsDebug.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

class nsWeakReference final : public nsIWeakReference {
 public:
  // nsISupports...
  NS_DECL_ISUPPORTS

  // nsIWeakReference...
  NS_DECL_NSIWEAKREFERENCE

 private:
  friend class nsSupportsWeakReference;

  explicit nsWeakReference(nsSupportsWeakReference* aReferent)
      : nsIWeakReference(aReferent)
  // ...I can only be constructed by an |nsSupportsWeakReference|
  {}

  ~nsWeakReference()
  // ...I will only be destroyed by calling |delete| myself.
  {
    MOZ_WEAKREF_ASSERT_OWNINGTHREAD;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_wref_has_obj_dtor(mObject ? 1u : 0u) != 0u) {
#else
    if (mObject) {
#endif
      static_cast<nsSupportsWeakReference*>(mObject)->NoticeProxyDestruction();
    }
  }

  void NoticeReferentDestruction()
  // ...called (only) by an |nsSupportsWeakReference| from _its_ dtor.
  {
    MOZ_WEAKREF_ASSERT_OWNINGTHREAD;
    mObject = nullptr;
  }
};

nsresult nsQueryReferent::operator()(const nsIID& aIID, void** aAnswer) const {
  nsresult status;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_wref_has_weak_ptr(mWeakPtr ? 1u : 0u) != 0u) {
    if (fb_xpcom_wref_rv_failed(
            static_cast<uint32_t>(status = mWeakPtr->QueryReferent(aIID, aAnswer))) != 0u) {
      *aAnswer = nullptr;
    }
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (fb_xpcom_wref_has_err_ptr(mErrorPtr ? 1u : 0u) != 0u) {
    *mErrorPtr = status;
  }
#else
  if (mWeakPtr) {
    if (NS_FAILED(status = mWeakPtr->QueryReferent(aIID, aAnswer))) {
      *aAnswer = nullptr;
    }
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (mErrorPtr) {
    *mErrorPtr = status;
  }
#endif
  return status;
}

nsIWeakReference* NS_GetWeakReference(nsISupportsWeakReference* aInstancePtr,
                                      nsresult* aErrorPtr) {
  nsresult status;

  nsIWeakReference* result = nullptr;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_wref_has_inst(aInstancePtr ? 1u : 0u) != 0u) {
#else
  if (aInstancePtr) {
#endif
    status = aInstancePtr->GetWeakReference(&result);
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (aErrorPtr) {
    *aErrorPtr = status;
  }

  return result;
}

nsIWeakReference*  // or else |already_AddRefed<nsIWeakReference>|
NS_GetWeakReference(nsISupports* aInstancePtr, nsresult* aErrorPtr) {
  nsresult status;

  nsIWeakReference* result = nullptr;

  if (aInstancePtr) {
    nsCOMPtr<nsISupportsWeakReference> factoryPtr =
        do_QueryInterface(aInstancePtr, &status);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_wref_has_factory(factoryPtr ? 1u : 0u) != 0u) {
#else
    if (factoryPtr) {
#endif
      status = factoryPtr->GetWeakReference(&result);
    }
    // else, |status| has already been set by |do_QueryInterface|
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (aErrorPtr) {
    *aErrorPtr = status;
  }
  return result;
}

nsresult nsSupportsWeakReference::GetWeakReference(
    nsIWeakReference** aInstancePtr) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_wref_has_out_ptr(aInstancePtr ? 1u : 0u) == 0u) {
    return NS_ERROR_NULL_POINTER;
  }

  if (fb_xpcom_wref_has_proxy(mProxy ? 1u : 0u) == 0u) {
    mProxy = new nsWeakReference(this);
  } else {
#else
  if (!aInstancePtr) {
    return NS_ERROR_NULL_POINTER;
  }

  if (!mProxy) {
    mProxy = new nsWeakReference(this);
  } else {
#endif
    MOZ_WEAKREF_ASSERT_OWNINGTHREAD_DELEGATED(mProxy);
  }
  RefPtr<nsWeakReference> rval = mProxy;
  rval.forget(aInstancePtr);

  return NS_OK;
}

NS_IMPL_ISUPPORTS(nsWeakReference, nsIWeakReference)

NS_IMETHODIMP
nsWeakReference::QueryReferentFromScript(const nsIID& aIID,
                                         void** aInstancePtr) {
  return QueryReferent(aIID, aInstancePtr);
}

nsresult nsIWeakReference::QueryReferent(const nsIID& aIID,
                                         void** aInstancePtr) {
  MOZ_WEAKREF_ASSERT_OWNINGTHREAD;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_wref_has_referent(mObject ? 1u : 0u) == 0u) {
#else
  if (!mObject) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

  return mObject->QueryInterface(aIID, aInstancePtr);
}

size_t nsWeakReference::SizeOfOnlyThis(mozilla::MallocSizeOf aMallocSizeOf) {
  return aMallocSizeOf(this);
}

void nsSupportsWeakReference::ClearWeakReferences() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_wref_clear_has_proxy(mProxy ? 1u : 0u) != 0u) {
#else
  if (mProxy) {
#endif
    mProxy->NoticeReferentDestruction();
    mProxy = nullptr;
  }
}
