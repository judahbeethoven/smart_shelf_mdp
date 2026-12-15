#pragma once
// The dashboard page and the /api/shelf JSON endpoint. Reads slot state through shelf.h only.

void webBegin();  // register routes and start the server (call once, after netConnect())
void webHandle(); // serve pending requests; also usable as the afterEach callback for shelfScanAll()
