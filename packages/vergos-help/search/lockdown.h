#pragma once

// Holds every thread of this process, for good, to what answering a question
// needs. It can't make a socket or use another one than those already open,
// start a program, or open a file for writing. False when the kernel refused.
bool lockDown();

// No memory of this process ends up in a crash report, where a question
// could be read.
void keepOutOfCrashReports();
