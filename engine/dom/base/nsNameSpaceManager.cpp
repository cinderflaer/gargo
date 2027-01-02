/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * A class for managing namespace IDs and mapping back and forth
 * between namespace IDs and namespace URIs.
 */

#include "nsNameSpaceManager.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "mozilla/ClearOnShutdown.h"
#include "mozilla/Preferences.h"
#include "mozilla/StaticPrefs_dom.h"
#include "mozilla/dom/Document.h"
#include "mozilla/dom/Element.h"
#include "mozilla/dom/NodeInfo.h"
#include "nsAtom.h"
#include "nsCOMArray.h"
#include "nsContentCreatorFunctions.h"
#include "nsContentUtils.h"
#include "nsGkAtoms.h"
#include "nsString.h"
#include "nscore.h"

using namespace mozilla;
using namespace mozilla::dom;

static constexpr const char* kPrefSVGDisabled = "svg.disabled";
static constexpr const char* kPrefMathMLDisabled = "mathml.disabled";
static constexpr const char* kObservedNSPrefs[] = {kPrefMathMLDisabled,
                                                   kPrefSVGDisabled};

StaticRefPtr<nsNameSpaceManager> nsNameSpaceManager::sInstance;

/* static */
nsNameSpaceManager* nsNameSpaceManager::GetInstance() {
  if (!sInstance) {
    sInstance = new nsNameSpaceManager();
    if (sInstance->Init()) {
      ClearOnShutdown(&sInstance);
    } else {
      delete sInstance;
      sInstance = nullptr;
    }
  }

  return sInstance;
}

bool nsNameSpaceManager::Init() {
  nsresult rv;
#define REGISTER_NAMESPACE(uri, id)        \
  rv = AddNameSpace(dont_AddRef(uri), id); \
  NS_ENSURE_SUCCESS(rv, false)

#define REGISTER_DISABLED_NAMESPACE(uri, id)       \
  rv = AddDisabledNameSpace(dont_AddRef(uri), id); \
  NS_ENSURE_SUCCESS(rv, false)

  mozilla::Preferences::RegisterCallbacks(nsNameSpaceManager::PrefChanged,
                                          kObservedNSPrefs, this);

  PrefChanged(nullptr);

  // Need to be ordered according to ID.
  MOZ_ASSERT(mURIArray.IsEmpty());
  REGISTER_NAMESPACE(nsGkAtoms::_empty, kNameSpaceID_None);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xmlns, kNameSpaceID_XMLNS);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xml, kNameSpaceID_XML);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xhtml, kNameSpaceID_XHTML);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xlink, kNameSpaceID_XLink);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xslt, kNameSpaceID_XSLT);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_mathml, kNameSpaceID_MathML);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_rdf, kNameSpaceID_RDF);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_xul, kNameSpaceID_XUL);
  REGISTER_NAMESPACE(nsGkAtoms::nsuri_svg, kNameSpaceID_SVG);
  REGISTER_DISABLED_NAMESPACE(nsGkAtoms::nsuri_mathml,
                              kNameSpaceID_disabled_MathML);
  REGISTER_DISABLED_NAMESPACE(nsGkAtoms::nsuri_svg, kNameSpaceID_disabled_SVG);

#undef REGISTER_NAMESPACE
#undef REGISTER_DISABLED_NAMESPACE

  return true;
}

nsresult nsNameSpaceManager::RegisterNameSpace(const nsAString& aURI,
                                               int32_t& aNameSpaceID) {
  RefPtr<nsAtom> atom = NS_Atomize(aURI);
  return RegisterNameSpace(atom.forget(), aNameSpaceID);
}

nsresult nsNameSpaceManager::RegisterNameSpace(already_AddRefed<nsAtom> aURI,
                                               int32_t& aNameSpaceID) {
  RefPtr<nsAtom> atom = aURI;
  nsresult rv = NS_OK;
  if (atom == nsGkAtoms::_empty) {
    aNameSpaceID = kNameSpaceID_None;  // xmlns="", see bug 75700 for details
    return NS_OK;
  }

  if (!mURIToIDTable.Get(atom, &aNameSpaceID)) {
    aNameSpaceID = mURIArray.Length();

    rv = AddNameSpace(atom.forget(), aNameSpaceID);
    if (NS_FAILED(rv)) {
      aNameSpaceID = kNameSpaceID_Unknown;
    }
  }

  MOZ_ASSERT(aNameSpaceID >= -1, "Bogus namespace ID");

  return rv;
}

nsresult nsNameSpaceManager::GetNameSpaceURI(int32_t aNameSpaceID,
                                             nsAString& aURI) {
  MOZ_ASSERT(aNameSpaceID >= 0, "Bogus namespace ID");

  // We have historically treated GetNameSpaceURI calls for kNameSpaceID_None
  // as erroneous.
  if (aNameSpaceID <= 0 || aNameSpaceID >= int32_t(mURIArray.Length())) {
    aURI.Truncate();

    return NS_ERROR_ILLEGAL_VALUE;
  }

  mURIArray.ElementAt(aNameSpaceID)->ToString(aURI);

  return NS_OK;
}

int32_t nsNameSpaceManager::GetNameSpaceID(const nsAString& aURI,
                                           bool aInChromeDoc) {
  if (aURI.IsEmpty()) {
    return kNameSpaceID_None;  // xmlns="", see bug 75700 for details
  }

  RefPtr<nsAtom> atom = NS_Atomize(aURI);
  return GetNameSpaceID(atom, aInChromeDoc);
}

int32_t nsNameSpaceManager::GetNameSpaceID(nsAtom* aURI, bool aInChromeDoc) {
  if (aURI == nsGkAtoms::_empty) {
    return kNameSpaceID_None;  // xmlns="", see bug 75700 for details
  }

  int32_t nameSpaceID;
  if (!aInChromeDoc && (mMathMLDisabled || mSVGDisabled) &&
      mDisabledURIToIDTable.Get(aURI, &nameSpaceID) &&
      ((mMathMLDisabled && kNameSpaceID_disabled_MathML == nameSpaceID) ||
       (mSVGDisabled && kNameSpaceID_disabled_SVG == nameSpaceID))) {
    MOZ_ASSERT(nameSpaceID >= 0, "Bogus namespace ID");
    return nameSpaceID;
  }
  if (mURIToIDTable.Get(aURI, &nameSpaceID)) {
    MOZ_ASSERT(nameSpaceID >= 0, "Bogus namespace ID");
    return nameSpaceID;
  }

  return kNameSpaceID_Unknown;
}

// static
const char* nsNameSpaceManager::GetNameSpaceDisplayName(uint32_t aNameSpaceID) {
  static const char* kNSURIs[] = {"([none])", "(xmlns)", "(xml)",    "(xhtml)",
                                  "(XLink)",  "(XSLT)",  "(MathML)", "(RDF)",
                                  "(XUL)",    "(SVG)"};
  if (aNameSpaceID < std::size(kNSURIs)) {
    return kNSURIs[aNameSpaceID];
  }
  return "";
}

nsresult NS_NewElement(Element** aResult,
                       already_AddRefed<mozilla::dom::NodeInfo> aNodeInfo,
                       FromParser aFromParser, const nsAString* aIs) {
  return NS_NewElement(aResult, std::move(aNodeInfo), aFromParser, aIs,
                       Nothing());
}

nsresult NS_NewElement(
    Element** aResult, already_AddRefed<mozilla::dom::NodeInfo> aNodeInfo,
    FromParser aFromParser, const nsAString* aIs,
    Maybe<RefPtr<CustomElementRegistry>> aCustomElementRegistry) {
  RefPtr<nsAtom> isAtom = aIs ? NS_AtomizeMainThread(*aIs) : nullptr;
  return NS_NewElement(aResult, std::move(aNodeInfo), aFromParser, isAtom,
                       nullptr, std::move(aCustomElementRegistry));
}

nsresult NS_NewElement(Element** aResult,
                       already_AddRefed<mozilla::dom::NodeInfo> aNodeInfo,
                       FromParser aFromParser, nsAtom* aIsAtom,
                       CustomElementDefinition* aDefinition) {
  return NS_NewElement(aResult, std::move(aNodeInfo), aFromParser, aIsAtom,
                       aDefinition, Nothing());
}

nsresult NS_NewElement(
    Element** aResult, already_AddRefed<mozilla::dom::NodeInfo> aNodeInfo,
    FromParser aFromParser, nsAtom* aIsAtom,
    CustomElementDefinition* aDefinition,
    Maybe<RefPtr<CustomElementRegistry>> aCustomElementRegistry) {
  RefPtr<mozilla::dom::NodeInfo> ni = aNodeInfo;
  int32_t ns = ni->NamespaceID();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_nsm8_is_xhtml(static_cast<uint32_t>(ns), static_cast<uint32_t>(kNameSpaceID_XHTML)) != 0u) {
#else
  if (ns == kNameSpaceID_XHTML) {
#endif
    return NS_NewHTMLElement(aResult, ni.forget(), aFromParser, aIsAtom,
                             aDefinition, std::move(aCustomElementRegistry));
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_nsm8_is_xul(static_cast<uint32_t>(ns), static_cast<uint32_t>(kNameSpaceID_XUL)) != 0u) {
#else
  if (ns == kNameSpaceID_XUL) {
#endif
    return NS_NewXULElement(aResult, ni.forget(), aFromParser, aIsAtom,
                            aDefinition, std::move(aCustomElementRegistry));
  }

  if (ns == kNameSpaceID_MathML && !ni->NodeInfoManager()->MathMLEnabled()) {
    ni = ni->NodeInfoManager()->GetNodeInfo(ni->NameAtom(), ni->GetPrefixAtom(),
                                            kNameSpaceID_disabled_MathML,
                                            ni->NodeType(), ni->GetExtraName());
    ns = kNameSpaceID_disabled_MathML;
  } else if (ns == kNameSpaceID_SVG && !ni->NodeInfoManager()->SVGEnabled()) {
    ni = ni->NodeInfoManager()->GetNodeInfo(ni->NameAtom(), ni->GetPrefixAtom(),
                                            kNameSpaceID_disabled_SVG,
                                            ni->NodeType(), ni->GetExtraName());
    ns = kNameSpaceID_disabled_SVG;
  }

  nsresult rv;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_nsm8_is_mathml(static_cast<uint32_t>(ns), static_cast<uint32_t>(kNameSpaceID_MathML)) != 0u) {
#else
  if (ns == kNameSpaceID_MathML) {
#endif
    rv = NS_NewMathMLElement(aResult, ni.forget());
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_dom_nsm8_is_svg(static_cast<uint32_t>(ns), static_cast<uint32_t>(kNameSpaceID_SVG)) != 0u) {
#else
  } else if (ns == kNameSpaceID_SVG) {
#endif
    rv = NS_NewSVGElement(aResult, ni.forget(), aFromParser);
  } else {
    rv = NS_NewXMLElement(aResult, ni.forget());
  }

  // For non-XHTML/XUL elements (which don't go through NewXULOrHTMLElement),
  // set the custom element registry on the created element.
  if (NS_SUCCEEDED(rv) && *aResult &&
      mozilla::StaticPrefs::dom_scoped_custom_element_registries_enabled()) {
    if (aCustomElementRegistry.isSome()) {
      RefPtr<CustomElementRegistry> registry = aCustomElementRegistry.value();
      if (registry) {
        (*aResult)->SetCustomElementRegistry(registry);
      } else {
        (*aResult)->SetNullCustomElementRegistry();
      }
#ifdef MOZ_FIREBLOOD_GECKO
    } else if (fb_dom_w78_13_nsnamesp_1(static_cast<uint32_t>(aFromParser), static_cast<uint32_t>(FromParser::NOT_FROM_PARSER)) != 0u) {
#else
    } else if (aFromParser == FromParser::NOT_FROM_PARSER) {
#endif
      if (Document* doc = (*aResult)->OwnerDoc()) {
        if (CustomElementRegistry* globalRegistry =
                doc->GetEffectiveGlobalCustomElementRegistry()) {
          (*aResult)->SetCustomElementRegistry(globalRegistry);
        }
      }
    }
  }

  return rv;
}

bool nsNameSpaceManager::HasElementCreator(int32_t aNameSpaceID) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_dom_nsm_has_element_creator(aNameSpaceID, kNameSpaceID_XHTML,
                                        kNameSpaceID_XUL, kNameSpaceID_MathML,
                                        kNameSpaceID_SVG);
#else
  return aNameSpaceID == kNameSpaceID_XHTML ||
         aNameSpaceID == kNameSpaceID_XUL ||
         aNameSpaceID == kNameSpaceID_MathML ||
         aNameSpaceID == kNameSpaceID_SVG || false;
#endif
}

nsresult nsNameSpaceManager::AddNameSpace(already_AddRefed<nsAtom> aURI,
                                          const int32_t aNameSpaceID) {
  RefPtr<nsAtom> uri = aURI;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w80_15_nsnamesp_1(static_cast<int64_t>(aNameSpaceID), static_cast<int64_t>(0)) != 0u) {
#else
  if (aNameSpaceID < 0) {
#endif
    // We've wrapped...  Can't do anything else here; just bail.
    return NS_ERROR_OUT_OF_MEMORY;
  }

  MOZ_ASSERT(aNameSpaceID == (int32_t)mURIArray.Length());
  mURIArray.AppendElement(uri.forget());
  mURIToIDTable.InsertOrUpdate(mURIArray.LastElement(), aNameSpaceID);

  return NS_OK;
}

nsresult nsNameSpaceManager::AddDisabledNameSpace(already_AddRefed<nsAtom> aURI,
                                                  const int32_t aNameSpaceID) {
  RefPtr<nsAtom> uri = aURI;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w80_15_nsnamesp_2(static_cast<int64_t>(aNameSpaceID), static_cast<int64_t>(0)) != 0u) {
#else
  if (aNameSpaceID < 0) {
#endif
    // We've wrapped...  Can't do anything else here; just bail.
    return NS_ERROR_OUT_OF_MEMORY;
  }

  MOZ_ASSERT(aNameSpaceID == (int32_t)mURIArray.Length());
  mURIArray.AppendElement(uri.forget());
  mDisabledURIToIDTable.InsertOrUpdate(mURIArray.LastElement(), aNameSpaceID);

  return NS_OK;
}

// static
void nsNameSpaceManager::PrefChanged(const char* aPref, void* aSelf) {
  static_cast<nsNameSpaceManager*>(aSelf)->PrefChanged(aPref);
}

void nsNameSpaceManager::PrefChanged(const char* aPref) {
  mMathMLDisabled = mozilla::Preferences::GetBool(kPrefMathMLDisabled);
  mSVGDisabled = mozilla::Preferences::GetBool(kPrefSVGDisabled);
}
