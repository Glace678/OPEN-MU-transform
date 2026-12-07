# Castle Siege: the weekly UTC state machine

The realm owns one clock. The existing plug-in constructor chooses the system clock; the overload accepts a
`TimeProvider`. The same instance supplies the context's remaining time, periodic persistence, notifications,
participant sampling and Crown/switch/statue AI. Calendar periods are half-open UTC intervals: the boundary belongs
to the new state, even if the periodic runner woke up late. The stored start time is the scheduled boundary, not the
time at which the runner happened to process it. A configuration containing EndCycle keeps its early-registration
behavior, including restart recovery.

| Responsibility | Where to look |
| --- | --- |
| Calculate the current and next configured period | CastleSiegeSchedule |
| Drive initialization, countdowns, economy and NPC save cadence | CastleSiegePlugIn |
| Prepare, start and settle a battle and reset the cycle | CastleSiegePlugIn.Phases |
| Register guilds, retain selection, synchronize sides and persistence | CastleSiegeContext partials |
| Award participant/guild receipts and check Crown holds | CastleSiegeParticipantTracker and CastleSiegeCrownMechanics |
| Manage structures and stable membership snapshots | CastleSiegeNpcController and CastleSiegeNpcRoster |

A single execution gate coordinates state transitions and player actions. The Crown and switch periodic callbacks
try the same gate without creating detached continuations. A busy gate skips a sample; Crown accumulation uses the
observed clock and the existing maximum contribution per sample. Leaving a switch interrupts the channel; current
ownership is not replaced until the validated hold succeeds. End settlement retains its payment and guild-score
receipts until the appropriate cycle reset, so a repeated result calculation is not a second award.

Enumerating ActiveNpcs captures immutable membership. Adding, removing or despawning an NPC never invalidates an
enumerator another caller already holds. Mutable HP/upgrade fields are not a historical snapshot: gameplay actions
and persistence still synchronize these fields with the siege's execution gate. No database schema changes are
needed. A missing defense-structure row remains runtime-only until the persistence provider creates its mapped
entity during the first save. Use the clock-driven weekly-cycle and concurrent-reader tests as well as the existing independent economy,
Crown, eligibility, restart and NPC tests when changing these rules.
