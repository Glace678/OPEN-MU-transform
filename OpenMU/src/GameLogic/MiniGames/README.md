# Match clock, event order and shutdown

Blood Castle, Chaos Castle and Devil Square share a single lifecycle. Existing constructors use the system clock;
overloads accept a realm-owned TimeProvider. MatchDeadlines calculates absolute instants for entrance close, start,
expiry and exit. The clock supplies ranking timestamps too. A one-second timer wakes the engine; accumulated callback
counts do not define game time. A delayed wake considers all due phases. The deterministic TickAsync entry goes
through the same FIFO and invokes the same production transitions as the timer.

| State | What can happen next |
| --- | --- |
| Open | Reserve an entry once; close at the admission deadline. Refund when the minimum isn't met. |
| Closed | After the original countdown, start one match and initialize NPCs/terrain. |
| Playing | Process deaths, terrain changes, waves, item events and concrete status updates on the match writer. |
| Ended | Stop combat, clear active waves, rank and award at most once. Only the exit countdown remains. |
| Disposed | Stop the clock, drain admitted work, detach map/player subscriptions and release the instance. |

Map death events have synchronous delegate signatures. Their adapters enqueue work; they never start async void
handlers or unowned continuations. FIFO admission decides ties: a death admitted before the terminal tick counts,
and one admitted after settlement cannot change rankings or rewards. Callers awaiting an operation observe its
completion. Posted-operation errors are logged by the single reader; the end-of-match task owns cleanup. No map or
view callback is awaited while the roster lock is held. Ranking and reward boundaries are per match instance, not
global across a realm. Stable name order breaks score ties. Missing participants simply receive no score row.

The real-map tests drive a seven-day-sized jump after disposal and replay independent Devil Square matches from the
same starting state. Chaos Castle uses controllable explosion entropy in its test; production still uses the game's
normal random source. Do not replace elapsed-clock calculations with repeated subtraction from a countdown or
replace the event queue with fire-and-forget calls.
