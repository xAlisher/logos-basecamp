# Node (demo): a stub blockchain node for experiments

A QML-only app that pretends to be a Logos blockchain node, so the Basecamp experiments
(Activity, notifications, the feed, search) can be demoed without a real node or chain.
Nothing here talks to a network.

A fast clock (one epoch = 360 slots, 90 s at 1×, 23 s at 4×) drives: starting, catching up,
online, peers lost and back; blocks and the leader lottery; PoW mining with auto-claim;
epochs; leader vouchers that become claimable at the next epoch; manual claim and an
optional auto-claim at a random time in each epoch (the 12-12 standup topic).

## Events

| Event | Goes to | Why there |
|---|---|---|
| `node.online` (first time / back online) | notification, `success`, tag `node-state` | the person cares; replaces the offline one |
| `node.offline` (lost peers) | notification, `warning`, tag `node-state` | needs them |
| `vouchers.claimable` (at an epoch start, when auto-claim is off) | notification, `info`, tag `vouchers` | money waiting |
| `vouchers.claimed` / `vouchers.claim_failed` | notification, tag `vouchers` (replaces the "ready") | outcome of their action |
| `epoch.started` | feed, `x.node_stub.epoch` | context, never urgent |
| `block.proposed` | feed, `x.node_stub.block` | good news, not a call to act |
| `pow.claimed` (mining auto-claim) | feed, `x.node_stub.mining` | happens often; a notification would be noise |
| `node.starting`, `node.catching_up`, `node.reconnected`, `node.stopped`, `vouchers.claim_sent` | this page's log only | steps, or the person's own action |

Every event is also a `nodeEvent(name, data)` signal on `nodeStubRoot` and a log line
`node_stub event {json}`. Notifications for an app whose tab is in front are read at once
(NOTIFICATIONS.md), so demo from another tab to see toasts and the badge.

Demo controls: **Win a block**, **Next epoch now**, **Lose peers**, **Speed 1×/4×**.

## Install

    LGX_CLI=<path to lgx> demos/install.sh <user-dir> node_stub

Headless check: /extra/tmp/exp-polish/ns-shots.sh (1280/700/390, audit: no overflow, no small
targets). Uses the 0.4.1 design system the app engine gets (no LogosSegmentedControl,
no Theme.windowClass yet), so the width classes are computed in the page.
