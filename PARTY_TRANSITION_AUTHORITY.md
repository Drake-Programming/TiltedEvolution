# Party-authoritative travel

This branch adds an opt-in travel coordinator intended for a local Nucleus Co-op party. It does not turn either Skyrim process into the server. The native Skyrim Together server remains the authority that owns the vote and transition state, while the party leader is the only client allowed to execute the approved door or fast-travel action.

## Enable it

Set the following server setting and restart the server:

```ini
[Gameplay]
bEnablePartyTransitionAuthority=true
```

Every client and the server must use the same build because this branch extends the network protocol. The setting defaults to `false`, so an unconfigured server retains normal Skyrim Together travel behavior.

## Transition flow

1. Any party member activates a teleport door or selects a discovered world-map marker.
2. The client suppresses Skyrim's original transition before it begins and asks the server to open one transaction for that party.
3. The initiator is treated as approving. Every other current party member receives an Accept/Decline notification and is soft-locked while the vote is pending.
4. A decline, disconnect, party membership/leader change, unsafe player state, or the 20-second vote timeout cancels the transaction and unlocks everyone.
5. If a non-leader initiated the request from another cell, the server first moves the leader to the initiator's source location.
6. The leader activates the exact teleport door or invokes Skyrim's native `Game.FastTravel` for the exact map marker.
7. Only after the leader reports a stable destination does the server move every other member to the leader's acknowledged cell and position.
8. Each member acknowledges the regroup. The server then completes the transaction and unlocks the party. Execution has a 60-second timeout.

Only one travel transaction can be active per party. Combat, death/bleedout, loading, dialogue, inventory/container, lockpicking, crafting, barter, journal, console, and other blocking menus reject a proposal.

## Map-marker union

While the feature is enabled and a client is in a party, each client scans its discovered fast-travel markers once per second. The server stores the union for that party and sends it back to every member. This lets the leader execute an approved trip to a marker originally discovered by another member.

The marker-array reader supports Skyrim 1.6.1170 and the newer 1.7.99 layout used by `dev`. The rest of the build still needs the matching Address Library database for the installed Skyrim runtime.

## First test pass

Use a new test save and keep both Nucleus instances visible if possible.

- Leader opens an exterior-to-interior tavern door; verify the other player must accept and the leader loads first.
- Non-leader opens a dungeon door from a different cell; verify the leader rendezvous occurs before the door activation.
- Decline a request; verify neither player changes cells and both regain controls.
- Leave one client in combat or a blocking menu; verify the request is canceled.
- Let a vote expire; verify both clients unlock after about 20 seconds.
- Discover a marker on only the non-leader, then request it; verify it appears for the leader and the leader performs native fast travel first.
- Disconnect or change party leader during voting and during loading; verify the transaction aborts rather than regrouping to stale state.
- Try two doors at nearly the same time; verify only the first transaction proceeds.

Useful server log lines begin with `Party transition` and include the transaction, player, party, and cancellation reason values.

## Deliberately deferred

This first implementation coordinates teleport doors and world-map fast travel. Exclusive NPC dialogue, follower ownership, quest interaction locks, and general object-interaction serialization are separate follow-up features. Existing Skyrim Together quest-leader guidance still applies.
