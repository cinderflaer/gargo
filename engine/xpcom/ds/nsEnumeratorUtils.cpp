/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsEnumeratorUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "mozilla/RefPtr.h"
#include "nsCOMPtr.h"
#include "nsIStringEnumerator.h"
#include "nsSimpleEnumerator.h"

class EmptyEnumeratorImpl : public nsSimpleEnumerator,
                            public nsIUTF8StringEnumerator,
                            public nsIStringEnumerator {
 public:
  EmptyEnumeratorImpl() = default;

  // nsISupports interface. Not really inherited, but no mRefCnt.
  NS_DECL_ISUPPORTS_INHERITED

  // nsISimpleEnumerator
  NS_DECL_NSISIMPLEENUMERATOR
  NS_DECL_NSIUTF8STRINGENUMERATOR
  NS_DECL_NSISTRINGENUMERATORBASE
  // can't use NS_DECL_NSISTRINGENUMERATOR because they share the
  // HasMore() signature

  NS_IMETHOD GetNext(nsAString& aResult) override;

  static EmptyEnumeratorImpl* GetInstance() {
    static const EmptyEnumeratorImpl kInstance;
    return const_cast<EmptyEnumeratorImpl*>(&kInstance);
  }
};

// nsISupports interface
NS_IMETHODIMP_(MozExternalRefCountType)
EmptyEnumeratorImpl::AddRef(void) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_enum_empty_addref();
#else
  return 2;
#endif
}

NS_IMETHODIMP_(MozExternalRefCountType)
EmptyEnumeratorImpl::Release(void) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_enum_empty_release();
#else
  return 1;
#endif
}

NS_IMPL_QUERY_INTERFACE_INHERITED(EmptyEnumeratorImpl, nsSimpleEnumerator,
                                  nsIUTF8StringEnumerator, nsIStringEnumerator)

// nsISimpleEnumerator interface
NS_IMETHODIMP
EmptyEnumeratorImpl::HasMoreElements(bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aResult = fb_xpcom_enu2_empty_has_more() != 0u;
#else
  *aResult = false;
#endif
  return NS_OK;
}

NS_IMETHODIMP
EmptyEnumeratorImpl::HasMore(bool* aResult) {
  *aResult = false;
  return NS_OK;
}

NS_IMETHODIMP
EmptyEnumeratorImpl::GetNext(nsISupports** aResult) { return NS_ERROR_FAILURE; }

NS_IMETHODIMP
EmptyEnumeratorImpl::GetNext(nsACString& aResult) {
  return NS_ERROR_UNEXPECTED;
}

NS_IMETHODIMP
EmptyEnumeratorImpl::GetNext(nsAString& aResult) { return NS_ERROR_UNEXPECTED; }

NS_IMETHODIMP
EmptyEnumeratorImpl::StringIterator(nsIJSEnumerator** aRetVal) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

nsresult NS_NewEmptyEnumerator(nsISimpleEnumerator** aResult) {
  *aResult = EmptyEnumeratorImpl::GetInstance();
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////

class nsSingletonEnumerator final : public nsSimpleEnumerator {
 public:
  // nsISimpleEnumerator methods
  NS_IMETHOD HasMoreElements(bool* aResult) override;
  NS_IMETHOD GetNext(nsISupports** aResult) override;

  explicit nsSingletonEnumerator(nsISupports* aValue);

 private:
  ~nsSingletonEnumerator() override;

 protected:
  nsCOMPtr<nsISupports> mValue;
  bool mConsumed;
};

nsSingletonEnumerator::nsSingletonEnumerator(nsISupports* aValue)
    : mValue(aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  mConsumed = (fb_xpcom_enum_single_init_consumed(mValue ? 1u : 0u) != 0u);
#else
  mConsumed = (mValue ? false : true);
#endif
}

nsSingletonEnumerator::~nsSingletonEnumerator() = default;

NS_IMETHODIMP
nsSingletonEnumerator::HasMoreElements(bool* aResult) {
  MOZ_ASSERT(aResult != nullptr, "null ptr");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_has_out(aResult ? 1u : 0u) == 0u) {
#else
  if (!aResult) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  *aResult = (fb_xpcom_enum_has_more_not_consumed(mConsumed ? 1u : 0u) != 0u);
#else
  *aResult = !mConsumed;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsSingletonEnumerator::GetNext(nsISupports** aResult) {
  MOZ_ASSERT(aResult != nullptr, "null ptr");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_getnext_has_out(aResult ? 1u : 0u) == 0u) {
#else
  if (!aResult) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enum_is_consumed(mConsumed ? 1u : 0u) != 0u) {
#else
  if (mConsumed) {
#endif
    return NS_ERROR_FAILURE;
  }

  mConsumed = true;

  *aResult = mValue;
  NS_ADDREF(*aResult);
  return NS_OK;
}

nsresult NS_NewSingletonEnumerator(nsISimpleEnumerator** aResult,
                                   nsISupports* aSingleton) {
  RefPtr enumer = mozilla::MakeRefPtr<nsSingletonEnumerator>(aSingleton);
  enumer.forget(aResult);
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////

class nsUnionEnumerator final : public nsSimpleEnumerator {
 public:
  // nsISimpleEnumerator methods
  NS_IMETHOD HasMoreElements(bool* aResult) override;
  NS_IMETHOD GetNext(nsISupports** aResult) override;

  nsUnionEnumerator(nsISimpleEnumerator* aFirstEnumerator,
                    nsISimpleEnumerator* aSecondEnumerator);

 private:
  ~nsUnionEnumerator() override;

 protected:
  nsCOMPtr<nsISimpleEnumerator> mFirstEnumerator, mSecondEnumerator;
  bool mConsumed;
  bool mAtSecond;
};

nsUnionEnumerator::nsUnionEnumerator(nsISimpleEnumerator* aFirstEnumerator,
                                     nsISimpleEnumerator* aSecondEnumerator)
    : mFirstEnumerator(aFirstEnumerator),
      mSecondEnumerator(aSecondEnumerator),
#ifdef MOZ_FIREBLOOD_GECKO
      mConsumed(fb_xpcom_enu2_init_flag() != 0u),
      mAtSecond(fb_xpcom_enu2_init_flag() != 0u) {}
#else
      mConsumed(false),
      mAtSecond(false) {}
#endif

nsUnionEnumerator::~nsUnionEnumerator() = default;

NS_IMETHODIMP
nsUnionEnumerator::HasMoreElements(bool* aResult) {
  MOZ_ASSERT(aResult != nullptr, "null ptr");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_union_has_out(aResult ? 1u : 0u) == 0u) {
#else
  if (!aResult) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

  nsresult rv;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_union_consumed(mConsumed ? 1u : 0u) != 0u) {
#else
  if (mConsumed) {
#endif
    *aResult = false;
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enum_union_at_second(mAtSecond ? 1u : 0u) == 0u) {
#else
  if (!mAtSecond) {
#endif
    rv = mFirstEnumerator->HasMoreElements(aResult);
    if (NS_FAILED(rv)) {
      return rv;
    }

    if (*aResult) {
      return NS_OK;
    }

    mAtSecond = true;
  }

  rv = mSecondEnumerator->HasMoreElements(aResult);
  if (NS_FAILED(rv)) {
    return rv;
  }

  if (*aResult) {
    return NS_OK;
  }

  *aResult = false;
  mConsumed = true;
  return NS_OK;
}

NS_IMETHODIMP
nsUnionEnumerator::GetNext(nsISupports** aResult) {
  MOZ_ASSERT(aResult != nullptr, "null ptr");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_union_getnext_has_out(aResult ? 1u : 0u) == 0u) {
#else
  if (!aResult) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enu2_union_next_consumed(mConsumed ? 1u : 0u) != 0u) {
#else
  if (mConsumed) {
#endif
    return NS_ERROR_FAILURE;
  }

  if (!mAtSecond) {
    return mFirstEnumerator->GetNext(aResult);
  }

  return mSecondEnumerator->GetNext(aResult);
}

nsresult NS_NewUnionEnumerator(nsISimpleEnumerator** aResult,
                               nsISimpleEnumerator* aFirstEnumerator,
                               nsISimpleEnumerator* aSecondEnumerator) {
  *aResult = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t pick = fb_xpcom_enum_union_pick(aFirstEnumerator ? 1u : 0u,
                                          aSecondEnumerator ? 1u : 0u);
  if (fb_xpcom_enu2_union_pick_is_second(pick) != 0u) {
    *aResult = aSecondEnumerator;
  } else if (fb_xpcom_enu2_union_pick_is_first(pick) != 0u) {
    *aResult = aFirstEnumerator;
  } else {
    auto* enumer = new nsUnionEnumerator(aFirstEnumerator, aSecondEnumerator);
    *aResult = enumer;
  }
#else
  if (!aFirstEnumerator) {
    *aResult = aSecondEnumerator;
  } else if (!aSecondEnumerator) {
    *aResult = aFirstEnumerator;
  } else {
    auto* enumer = new nsUnionEnumerator(aFirstEnumerator, aSecondEnumerator);
    *aResult = enumer;
  }
#endif
  NS_ADDREF(*aResult);
  return NS_OK;
}
