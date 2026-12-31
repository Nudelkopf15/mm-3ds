#pragma once
// The files for tests are written in the background. The first write after turning the console on takes seconds on large cards, since the
// system looks for free space then, and nobody should have to wait for that.
#include <string>

/**
 * @param folder                        Where `spiel.txt` and the older ones are.
 * @param startFile                     File for `ctrMark`.
 * @param background                    False writes at once, for tests in an emulator.
 */
void ctrLogStart(const std::string &folder, const std::string &startFile, bool background);
const std::string &ctrLogFolder();
void ctrLogFinish(); // Writes what's left.
const char *ctrLogStartFile(); // What `ctrMark` has to open.
