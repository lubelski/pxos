// The simulator's web fetch worker (src/net/web_worker.h): no task; the
// main loop runs the waiting fetch, and the models (sim/web_model.cpp,
// sim/wifi_model.cpp) move the simulator's clock by what each part takes.

#include "net/web_worker.h"

bool startWebWorker(net::WebService&) { return true; }

void pollWebWorker(net::WebService& web) { web.work(); }
