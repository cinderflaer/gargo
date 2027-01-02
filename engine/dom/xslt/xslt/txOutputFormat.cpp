/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "txOutputFormat.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "txExpandedName.h"
#include "txXMLUtils.h"

txOutputFormat::txOutputFormat()
    : mMethod(eMethodNotSet),
      mOmitXMLDeclaration(eNotSet),
      mStandalone(eNotSet),
      mIndent(eNotSet) {}

txOutputFormat::~txOutputFormat() {
  txListIterator iter(&mCDATASectionElements);
  while (iter.hasNext()) delete (txExpandedName*)iter.next();
}

void txOutputFormat::reset() {
  mMethod = eMethodNotSet;
  mVersion.Truncate();
  if (mEncoding.IsEmpty()) mOmitXMLDeclaration = eNotSet;
  mStandalone = eNotSet;
  mPublicId.Truncate();
  mSystemId.Truncate();
  txListIterator iter(&mCDATASectionElements);
  while (iter.hasNext()) delete (txExpandedName*)iter.next();
  mIndent = eNotSet;
  mMediaType.Truncate();
}

void txOutputFormat::merge(txOutputFormat& aOutputFormat) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_txof_method_unset(static_cast<uint32_t>(mMethod), static_cast<uint32_t>(eMethodNotSet)))
    mMethod = aOutputFormat.mMethod;
#else
  if (mMethod == eMethodNotSet) mMethod = aOutputFormat.mMethod;
#endif

  if (mVersion.IsEmpty()) mVersion = aOutputFormat.mVersion;

  if (mEncoding.IsEmpty()) mEncoding = aOutputFormat.mEncoding;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_txof_omit_xml_unset(static_cast<uint32_t>(mOmitXMLDeclaration), static_cast<uint32_t>(eNotSet)))
#else
  if (mOmitXMLDeclaration == eNotSet)
#endif
    mOmitXMLDeclaration = aOutputFormat.mOmitXMLDeclaration;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_txof_standalone_unset(static_cast<uint32_t>(mStandalone), static_cast<uint32_t>(eNotSet)))
    mStandalone = aOutputFormat.mStandalone;
#else
  if (mStandalone == eNotSet) mStandalone = aOutputFormat.mStandalone;
#endif

  if (mPublicId.IsEmpty()) mPublicId = aOutputFormat.mPublicId;

  if (mSystemId.IsEmpty()) mSystemId = aOutputFormat.mSystemId;

  txListIterator iter(&aOutputFormat.mCDATASectionElements);
  txExpandedName* qName;
  while ((qName = (txExpandedName*)iter.next())) {
    mCDATASectionElements.add(qName);
    // XXX We need txList.clear()
    iter.remove();
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_txof_indent_unset(static_cast<uint32_t>(mIndent), static_cast<uint32_t>(eNotSet)))
    mIndent = aOutputFormat.mIndent;
#else
  if (mIndent == eNotSet) mIndent = aOutputFormat.mIndent;
#endif

  if (mMediaType.IsEmpty()) mMediaType = aOutputFormat.mMediaType;
}

void txOutputFormat::setFromDefaults() {
  switch (mMethod) {
    case eMethodNotSet: {
      mMethod = eXMLOutput;
      [[fallthrough]];
    }
    case eXMLOutput: {
      if (mVersion.IsEmpty()) mVersion.AppendLiteral("1.0");

      if (mEncoding.IsEmpty()) mEncoding.AppendLiteral("UTF-8");

      if (mOmitXMLDeclaration == eNotSet) mOmitXMLDeclaration = eFalse;

      if (mIndent == eNotSet) mIndent = eFalse;

      if (mMediaType.IsEmpty()) mMediaType.AppendLiteral("text/xml");

      break;
    }
    case eHTMLOutput: {
      if (mVersion.IsEmpty()) mVersion.AppendLiteral("4.0");

      if (mEncoding.IsEmpty()) mEncoding.AppendLiteral("UTF-8");

      if (mIndent == eNotSet) mIndent = eTrue;

      if (mMediaType.IsEmpty()) mMediaType.AppendLiteral("text/html");

      break;
    }
    case eTextOutput: {
      if (mEncoding.IsEmpty()) mEncoding.AppendLiteral("UTF-8");

      if (mMediaType.IsEmpty()) mMediaType.AppendLiteral("text/plain");

      break;
    }
  }
}
