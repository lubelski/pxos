// Where a cover is made (reader_covers.h, CoverWork::work): off the UI's
// loop, so the library's 0.3 to 1.3 s a cover never holds up a touch. The
// pictures in a book's text are made there too (reader_pictures.h).
//
// On the device, cover_worker_esp32.cpp starts a FreeRTOS task on core 0,
// beside the card copy's worker, while a job waits and none runs; it runs
// jobs as the App hands them out and ends after half a second with none,
// so its stack is held only while covers are being made.
// pollCoverWorker() does nothing there. The simulator links
// sim/cover_worker.cpp: no task, and pollCoverWorker() runs the waiting
// job in the main loop, so every run is the same.
#pragma once

#include "reader_covers.h"

// Each pass of the main loop: a task for the waiting job, if none runs.
void startCoverWorker(ui::CoverWork& work);
void pollCoverWorker(ui::CoverWork& work);
