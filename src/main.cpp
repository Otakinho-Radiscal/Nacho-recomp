// dcc - ReXGlue Recompiled Project

#include <rex/app/title_app.h>

#include "generated/default/dcc_init.h"

class DccApp : public rex::app::TitleApp {
 public:
  DccApp() : TitleApp("dcc", kPPCImageConfig) {}
};

REX_TITLE_APP(DccApp)
