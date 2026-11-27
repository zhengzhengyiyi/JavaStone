#pragma once

// Headless movement-parity test (--movement-test). Runs scripted scenarios
// (walk, run, jump, look) against a flat synthetic world and prints one
// state line per tick. tools/verify_movement.py replays the same scenarios
// through an independent port of the Java 1.14.4 physics and diffs the
// trajectories.
namespace client {
int runMovementTest();
}
