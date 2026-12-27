// The simulator's cover worker (src/ui/cover_worker.h): no task; the main
// loop runs the waiting job, and the model card keeps its own clock, so
// the job takes none of the simulated time.

#include "ui/cover_worker.h"

void startCoverWorker(ui::CoverWork&) {}

void pollCoverWorker(ui::CoverWork& work) { work.work(); }
