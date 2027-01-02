/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "jsapi.h"
#include "jsfriendapi.h"
#include "nsCycleCollectionParticipant.h"
#include "nsString.h"
#include "nsWrapperCacheInlines.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

void CycleCollectionNoteEdgeNameImpl(
    nsCycleCollectionTraversalCallback& aCallback, const char* aName,
    uint32_t aFlags) {
  nsAutoCString arrayEdgeName(aName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_is_array_flag(aFlags, CycleCollectionEdgeNameArrayFlag) != 0u) {
#else
  if (aFlags & CycleCollectionEdgeNameArrayFlag) {
#endif
    arrayEdgeName.AppendLiteral("[i]");
  }
  aCallback.NoteNextEdgeName(arrayEdgeName.get());
}

void nsCycleCollectionParticipant::NoteJSChild(JS::GCCellPtr aGCThing,
                                               const char* aName,
                                               void* aClosure) {
  nsCycleCollectionTraversalCallback* cb =
      static_cast<nsCycleCollectionTraversalCallback*>(aClosure);
  NS_CYCLE_COLLECTION_NOTE_EDGE_NAME(*cb, aName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_is_cc_kind(JS::IsCCTraceKind(aGCThing.kind()) ? 1u : 0u) != 0u) {
#else
  if (JS::IsCCTraceKind(aGCThing.kind())) {
#endif
    cb->NoteJSChild(aGCThing);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<JS::Value>* aPtr, const char* aName,
                              void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_val_is_gc(aPtr->unbarrieredGet().isGCThing() ? 1u : 0u) != 0u) {
#else
  if (aPtr->unbarrieredGet().isGCThing()) {
#endif
    mCallback(aPtr->unbarrieredGet().toGCCellPtr(), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<jsid>* aPtr, const char* aName,
                              void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_id_is_gc(aPtr->unbarrieredGet().isGCThing() ? 1u : 0u) != 0u) {
#else
  if (aPtr->unbarrieredGet().isGCThing()) {
#endif
    mCallback(aPtr->unbarrieredGet().toGCCellPtr(), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<JSObject*>* aPtr, const char* aName,
                              void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_has_obj(*aPtr ? 1u : 0u) != 0u) {
#else
  if (*aPtr) {
#endif
    mCallback(JS::GCCellPtr(aPtr->unbarrieredGet()), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(nsWrapperCache* aPtr, const char* aName,
                              void* aClosure) const {
  JSObject* obj = aPtr->GetWrapperPreserveColor();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_has_wrapper(obj ? 1u : 0u) != 0u) {
#else
  if (obj) {
#endif
    mCallback(JS::GCCellPtr(obj), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::TenuredHeap<JSObject*>* aPtr,
                              const char* aName, void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_has_tenured(*aPtr ? 1u : 0u) != 0u) {
#else
  if (*aPtr) {
#endif
    mCallback(JS::GCCellPtr(aPtr->unbarrieredGetPtr()), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<JSFunction*>* aPtr, const char* aName,
                              void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_has_func(*aPtr ? 1u : 0u) != 0u) {
#else
  if (*aPtr) {
#endif
    mCallback(JS::GCCellPtr(aPtr->unbarrieredGet()), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<JSString*>* aPtr, const char* aName,
                              void* aClosure) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cct_has_str(*aPtr ? 1u : 0u) != 0u) {
#else
  if (*aPtr) {
#endif
    mCallback(JS::GCCellPtr(aPtr->unbarrieredGet()), aName, aClosure);
  }
}

void TraceCallbackFunc::Trace(JS::Heap<JSScript*>* aPtr, const char* aName,
                              void* aClosure) const {
  if (*aPtr) {
    mCallback(JS::GCCellPtr(aPtr->unbarrieredGet()), aName, aClosure);
  }
}
