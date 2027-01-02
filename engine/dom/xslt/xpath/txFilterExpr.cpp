/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "txExpr.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif
#include "txIXPathContext.h"
#include "txNodeSet.h"

using mozilla::WrapUnique;

//-- Implementation of FilterExpr --/

//-----------------------------/
//- Virtual methods from Expr -/
//-----------------------------/

/**
 * Evaluates this Expr based on the given context node and processor state
 * @param context the context node for evaluation of this Expr
 * @param ps the ProcessorState containing the stack information needed
 * for evaluation
 * @return the result of the evaluation
 * @see Expr
 **/
nsresult FilterExpr::evaluate(txIEvalContext* aContext,
                              txAExprResult** aResult) {
  *aResult = nullptr;

  RefPtr<txAExprResult> exprRes;
  nsresult rv = expr->evaluate(aContext, getter_AddRefs(exprRes));
  NS_ENSURE_SUCCESS(rv, rv);

  NS_ENSURE_TRUE(exprRes->getResultType() == txAExprResult::NODESET,
                 NS_ERROR_XSLT_NODESET_EXPECTED);

  RefPtr<txNodeSet> nodes =
      static_cast<txNodeSet*>(static_cast<txAExprResult*>(exprRes));
  // null out exprRes so that we can test for shared-ness
  exprRes = nullptr;

  RefPtr<txNodeSet> nonShared;
  rv = aContext->recycler()->getNonSharedNodeSet(nodes,
                                                 getter_AddRefs(nonShared));
  NS_ENSURE_SUCCESS(rv, rv);

  rv = evaluatePredicates(nonShared, aContext);
  NS_ENSURE_SUCCESS(rv, rv);

  *aResult = nonShared;
  NS_ADDREF(*aResult);

  return NS_OK;
}  //-- evaluate

TX_IMPL_EXPR_STUBS_BASE(FilterExpr, NODESET_RESULT)

Expr* FilterExpr::getSubExprAt(uint32_t aPos) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w89_21_txfilter_1(static_cast<int64_t>(aPos), static_cast<int64_t>(0)) != 0u) {
#else
  if (aPos == 0) {
#endif
    return expr.get();
  }
  return PredicateList::getSubExprAt(aPos - 1);
}

void FilterExpr::setSubExprAt(uint32_t aPos, Expr* aExpr) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w89_21_txfilter_2(static_cast<int64_t>(aPos), static_cast<int64_t>(0)) != 0u) {
#else
  if (aPos == 0) {
#endif
    (void)expr.release();
    expr = WrapUnique(aExpr);
  } else {
    PredicateList::setSubExprAt(aPos - 1, aExpr);
  }
}

bool FilterExpr::isSensitiveTo(ContextSensitivity aContext) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_dom_txfe_or_sensitive(
      expr->isSensitiveTo(aContext) ? 1u : 0u,
      PredicateList::isSensitiveTo(aContext) ? 1u : 0u);
#else
  return expr->isSensitiveTo(aContext) ||
         PredicateList::isSensitiveTo(aContext);
#endif
}

#ifdef TX_TO_STRING
void FilterExpr::toString(nsAString& str) {
  if (expr)
    expr->toString(str);
  else
    str.AppendLiteral("null");
  PredicateList::toString(str);
}
#endif
