#pragma once

// rln_notify_stub: a PROTOTYPE stand-in for the RLN module's membership state
// (docs/experiments/NOTIFICATIONS.md, "Module state"). Not a real module: the
// state is simulated, nothing talks to the allocator or the chain.
//
// State is primary. Any consumer (Basecamp, a chat app's backend) reads it with
// getMembershipState() at any time, so a late starter or one that missed an
// event still sees it, and hears membershipStateChanged when it changes.
//
// getMembershipState() -> JSON:
//   { status: none|requesting|waiting_chain|active|failed, reason,
//     intent: "rln.membership.get", network,
//     notify: important|activity|none, title, body, label }
// `notify`, `title`, `body` and `label` are the module's words for a
// notification; Basecamp shows them for the module and knows nothing of RLN.
//
// NO trailing `// comments` on declaration lines (the parser needs a `;`).

#include <string>

#include <logos_module_context.h>

class RlnNotifyStubImpl : public LogosModuleContext {
public:
    // The current membership state, as JSON (see above).
    std::string getMembershipState();

    // Simulate a real event: status is one of none, requesting, waiting_chain,
    // active, failed. Returns the new state.
    std::string simulate(const std::string& status);

    // Test only: a failed state whose button asks for `intent` instead, to
    // prove Basecamp refuses a button asking for what it must not.
    std::string simulateIntent(const std::string& intent);

    // Option (a), for comparison: the module posts the notification itself
    // through intents_module (basecamp.notifications.post). Returns the reply.
    std::string postOwnNotification();

logos_events:
    void membershipStateChanged(const std::string& state_json);

protected:
    void onContextReady() override;

private:
    std::string stateJson() const;
    void set(const std::string& status, const std::string& intent);

    std::string m_status = "none";
    std::string m_intent = "rln.membership.get";
};
