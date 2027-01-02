/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MultiLogCTVerifier.h"

#include "CTObjectsExtractor.h"
#include "CTSerialization.h"
#include "mozilla/StaticPrefs_security.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace ct {

using namespace mozilla::pkix;

MultiLogCTVerifier::MultiLogCTVerifier()
    : mSignatureCache(signature_cache_new(
                          StaticPrefs::security_pki_sct_signature_cache_size()),
                      signature_cache_free) {}

void MultiLogCTVerifier::AddLog(CTLogVerifier&& log) {
  mLogs.push_back(std::move(log));
}

pkix::Result MultiLogCTVerifier::Verify(
    Input cert, Input issuerSubjectPublicKeyInfo, Input sctListFromCert,
    Input sctListFromOCSPResponse, Input sctListFromTLSExtension, Time time,
    Maybe<Time> distrustAfterTime, CTVerifyResult& result) {
  assert(cert.GetLength() > 0);
  result.Reset();

  pkix::Result rv;

  // Verify embedded SCTs
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_mctv_check_embedded(
          static_cast<uint64_t>(issuerSubjectPublicKeyInfo.GetLength()),
          static_cast<uint64_t>(sctListFromCert.GetLength())) != 0) {
#else
  if (issuerSubjectPublicKeyInfo.GetLength() > 0 &&
      sctListFromCert.GetLength() > 0) {
#endif
    LogEntry precertEntry;
    rv = GetPrecertLogEntry(cert, issuerSubjectPublicKeyInfo, precertEntry);
    if (rv != Success) {
      return rv;
    }
    rv = VerifySCTs(sctListFromCert, precertEntry, SCTOrigin::Embedded, time,
                    distrustAfterTime, result);
    if (rv != Success) {
      return rv;
    }
  }

  LogEntry x509Entry;
  GetX509LogEntry(cert, x509Entry);

  // Verify SCTs from a stapled OCSP response
  if (sctListFromOCSPResponse.GetLength() > 0) {
    rv = VerifySCTs(sctListFromOCSPResponse, x509Entry, SCTOrigin::OCSPResponse,
                    time, distrustAfterTime, result);
    if (rv != Success) {
      return rv;
    }
  }

  // Verify SCTs from a TLS extension
  if (sctListFromTLSExtension.GetLength() > 0) {
    rv = VerifySCTs(sctListFromTLSExtension, x509Entry, SCTOrigin::TLSExtension,
                    time, distrustAfterTime, result);
    if (rv != Success) {
      return rv;
    }
  }
  return Success;
}

void DecodeSCTs(Input encodedSctList,
                std::vector<SignedCertificateTimestamp>& decodedSCTs,
                size_t& decodingErrors) {
  decodedSCTs.clear();

  Reader listReader;
  pkix::Result rv = DecodeSCTList(encodedSctList, listReader);
  if (rv != Success) {
    decodingErrors++;
    return;
  }

  while (!listReader.AtEnd()) {
    Input encodedSct;
    rv = ReadSCTListItem(listReader, encodedSct);
    if (rv != Success) {
      decodingErrors++;
      return;
    }

    Reader encodedSctReader(encodedSct);
    SignedCertificateTimestamp sct;
    rv = DecodeSignedCertificateTimestamp(encodedSctReader, sct);
    if (rv != Success) {
      decodingErrors++;
      continue;
    }
    decodedSCTs.push_back(std::move(sct));
  }
}

pkix::Result MultiLogCTVerifier::VerifySCTs(Input encodedSctList,
                                            const LogEntry& expectedEntry,
                                            SCTOrigin origin, Time time,
                                            Maybe<Time> distrustAfterTime,
                                            CTVerifyResult& result) {
  std::vector<SignedCertificateTimestamp> decodedSCTs;
  DecodeSCTs(encodedSctList, decodedSCTs, result.decodingErrors);
  for (auto sct : decodedSCTs) {
    pkix::Result rv = VerifySingleSCT(std::move(sct), expectedEntry, origin,
                                      time, distrustAfterTime, result);
    if (rv != Success) {
      return rv;
    }
  }
  return Success;
}

pkix::Result MultiLogCTVerifier::VerifySingleSCT(
    SignedCertificateTimestamp&& sct, const LogEntry& expectedEntry,
    SCTOrigin origin, Time time, Maybe<Time> distrustAfterTime,
    CTVerifyResult& result) {
#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_sec_mctv_origin_bucket(
      static_cast<int32_t>(origin), static_cast<int32_t>(SCTOrigin::Embedded),
      static_cast<int32_t>(SCTOrigin::TLSExtension),
      static_cast<int32_t>(SCTOrigin::OCSPResponse))) {
    case 1:
      result.embeddedSCTs++;
      break;
    case 2:
      result.sctsFromTLSHandshake++;
      break;
    case 3:
      result.sctsFromOCSP++;
      break;
    default:
      break;
  }
#else
  switch (origin) {
    case SCTOrigin::Embedded:
      result.embeddedSCTs++;
      break;
    case SCTOrigin::TLSExtension:
      result.sctsFromTLSHandshake++;
      break;
    case SCTOrigin::OCSPResponse:
      result.sctsFromOCSP++;
      break;
  }
#endif

  CTLogVerifier* matchingLog = nullptr;
  for (auto& log : mLogs) {
    if (log.keyId() == sct.logId) {
      matchingLog = &log;
      break;
    }
  }

  if (!matchingLog) {
    // SCT does not match any known log.
    result.sctsFromUnknownLogs++;
    return Success;
  }

  if (!matchingLog->SignatureParametersMatch(sct.signature)) {
    // SCT signature parameters do not match the log's.
    result.sctsWithInvalidSignatures++;
    return Success;
  }

  pkix::Result rv =
      matchingLog->Verify(expectedEntry, sct, mSignatureCache.get());
  if (rv != Success) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_sec_mctv_is_bad_sig(
            static_cast<uint32_t>(rv),
            static_cast<uint32_t>(pkix::Result::ERROR_BAD_SIGNATURE)) != 0) {
#else
    if (rv == pkix::Result::ERROR_BAD_SIGNATURE) {
#endif
      result.sctsWithInvalidSignatures++;
      return Success;
    }
    return rv;
  }

  // Make sure the timestamp is legitimate (not in the future).
  // SCT's |timestamp| is measured in milliseconds since the epoch,
  // ignoring leap seconds. When converting it to a second-level precision
  // pkix::Time, we round down.
#ifdef MOZ_FIREBLOOD_GECKO
  Time sctTime = TimeFromEpochInSeconds(fb_sec_mctv_sct_time_sec(sct.timestamp));
#else
  Time sctTime = TimeFromEpochInSeconds(sct.timestamp / 1000u);
#endif
  if (sctTime > time) {
    result.sctsWithInvalidTimestamps++;
    return Success;
  }

  // If the root has a distrustAfter time, ensure that the SCT's timestamp is
  // not after that time.
  if (distrustAfterTime.isSome() && sctTime > distrustAfterTime.value()) {
    result.sctsWithDistrustedTimestamps++;
    return Success;
  }

  VerifiedSCT verifiedSct(std::move(sct), origin, matchingLog->operatorId(),
                          matchingLog->state(), matchingLog->format(),
                          matchingLog->timestamp());
  result.verifiedScts.push_back(std::move(verifiedSct));
  return Success;
}

}  // namespace ct
}  // namespace mozilla
