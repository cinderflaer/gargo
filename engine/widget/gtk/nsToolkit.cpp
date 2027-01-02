/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsGTKToolkit.h"
#include "nscore.h"  // needed for 'nullptr'

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

nsGTKToolkit* nsGTKToolkit::gToolkit = nullptr;

//-------------------------------------------------------------------------------
// Return the toolkit. If a toolkit does not yet exist, then one will be
// created.
//-------------------------------------------------------------------------------
// static
nsGTKToolkit* nsGTKToolkit::GetToolkit() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_gtktoolkit_need_create(gToolkit ? 1u : 0u)) {
    gToolkit = new nsGTKToolkit();
  }
#else
  if (!gToolkit) {
    gToolkit = new nsGTKToolkit();
  }
#endif

  return gToolkit;
}
