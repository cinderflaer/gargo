/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsINIParserImpl.h"

#include "nsINIParser.h"
#include "nsStringEnumerator.h"
#include "nsTArray.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

class nsINIParserImpl final : public nsIINIParser, public nsIINIParserWriter {
  ~nsINIParserImpl() = default;

 public:
  NS_DECL_ISUPPORTS
  NS_DECL_NSIINIPARSER
  NS_DECL_NSIINIPARSERWRITER

  nsresult Init(nsIFile* aINIFile, bool* aContainedErrors) {
    return mParser.Init(aINIFile, aContainedErrors);
  }

 private:
  nsINIParser mParser;
  bool ContainsNull(const nsACString& aStr);
};

NS_IMPL_ISUPPORTS(nsINIParserFactory, nsIINIParserFactory)

NS_IMETHODIMP
nsINIParserFactory::CreateINIParser(nsIFile* aINIFile, bool* aContainedErrors,
                                    nsIINIParser** aResult) {
  *aResult = nullptr;

  RefPtr<nsINIParserImpl> p(new nsINIParserImpl());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini_has_file(aINIFile ? 1u : 0u) != 0u) {
#else
  if (aINIFile) {
#endif
    nsresult rv = p->Init(aINIFile, aContainedErrors);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ini3_init_rv_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
    if (NS_FAILED(rv)) {
#endif
      return rv;
    }
  }

  p.forget(aResult);
  return NS_OK;
}

NS_IMPL_ISUPPORTS(nsINIParserImpl, nsIINIParser, nsIINIParserWriter)

bool nsINIParserImpl::ContainsNull(const nsACString& aStr) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ini_contains_null(
             reinterpret_cast<const uint8_t*>(aStr.BeginReading()),
             aStr.Length()) != 0;
#else
  return aStr.CountChar('\0') > 0;
#endif
}

NS_IMETHODIMP
nsINIParserImpl::GetSections(nsIUTF8StringEnumerator** aResult) {
  nsTArray<nsCString>* strings = new nsTArray<nsCString>;

  nsresult rv = mParser.GetSections([&strings](const char* aSection) {
    strings->AppendElement()->Assign(aSection);
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_xpcom_ini3_bool_true() != 0u;
#else
    return true;
#endif
  });

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini3_get_sec_ok(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_SUCCEEDED(rv)) {
#endif
    rv = NS_NewAdoptingUTF8StringEnumerator(aResult, strings);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini_should_free(NS_FAILED(rv) ? 1u : 0u) != 0u) {
    delete strings;
  }
#else
  if (NS_FAILED(rv)) {
    delete strings;
  }
#endif

  return rv;
}

NS_IMETHODIMP
nsINIParserImpl::GetKeys(const nsACString& aSection,
                         nsIUTF8StringEnumerator** aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini3_get_keys_has_null(ContainsNull(aSection) ? 1u : 0u) != 0u) {
#else
  if (ContainsNull(aSection)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsTArray<nsCString>* strings = new nsTArray<nsCString>;

  nsresult rv =
      mParser.GetStrings(PromiseFlatCString(aSection).get(),
                         [&strings](const char* aKey, const char* aValue) {
                           strings->AppendElement()->Assign(aKey);
#ifdef MOZ_FIREBLOOD_GECKO
                           return fb_xpcom_ini3_bool_keys_true() != 0u;
#else
                           return true;
#endif
                         });

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini3_get_keys_ok(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_SUCCEEDED(rv)) {
#endif
    rv = NS_NewAdoptingUTF8StringEnumerator(aResult, strings);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini3_get_keys_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    delete strings;
  }

  return rv;
}

NS_IMETHODIMP
nsINIParserImpl::GetString(const nsACString& aSection, const nsACString& aKey,
                           nsACString& aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini_has_null_pair(ContainsNull(aSection) ? 1u : 0u,
                                 ContainsNull(aKey) ? 1u : 0u) != 0u) {
#else
  if (ContainsNull(aSection) || ContainsNull(aKey)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  return mParser.GetString(PromiseFlatCString(aSection).get(),
                           PromiseFlatCString(aKey).get(), aResult);
}

NS_IMETHODIMP
nsINIParserImpl::InitFromString(const nsACString& aData,
                                bool* aContainedErrors) {
  return mParser.InitFromString(nsCString(aData), aContainedErrors);
}

NS_IMETHODIMP
nsINIParserImpl::DeleteString(const nsACString& aSection,
                              const nsACString& aKey) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini3_del_has_null_pair(ContainsNull(aSection) ? 1u : 0u,
                                      ContainsNull(aKey) ? 1u : 0u) != 0u) {
#else
  if (ContainsNull(aSection) || ContainsNull(aKey)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  return mParser.DeleteString(PromiseFlatCString(aSection).get(),
                              PromiseFlatCString(aKey).get());
}

NS_IMETHODIMP
nsINIParserImpl::SetString(const nsACString& aSection, const nsACString& aKey,
                           const nsACString& aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ini_has_null_triple(ContainsNull(aSection) ? 1u : 0u,
                                   ContainsNull(aKey) ? 1u : 0u,
                                   ContainsNull(aValue) ? 1u : 0u) != 0u) {
#else
  if (ContainsNull(aSection) || ContainsNull(aKey) || ContainsNull(aValue)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  return mParser.SetString(PromiseFlatCString(aSection).get(),
                           PromiseFlatCString(aKey).get(),
                           PromiseFlatCString(aValue).get());
}

NS_IMETHODIMP
nsINIParserImpl::WriteFile(nsIFile* aINIFile) {
  return mParser.WriteToFile(aINIFile);
}

NS_IMETHODIMP
nsINIParserImpl::WriteToString(nsACString& aOutput) {
  aOutput.Truncate();
  mParser.WriteToString(aOutput);

  return NS_OK;
}
