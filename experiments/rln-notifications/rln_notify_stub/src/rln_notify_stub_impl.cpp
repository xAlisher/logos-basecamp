#include "rln_notify_stub_impl.h"

#include <logos_sdk.h>

#include <nlohmann/json.hpp>

namespace {

struct Words {
    const char* reason;
    const char* notify;
    const char* title;
    const char* body;
};

// The module's own words per state. Only `failed` and `none` ask the person to
// act; `requesting` and `waiting_chain` are worth a quiet row; `active` clears.
Words wordsFor(const std::string& status)
{
    if (status == "failed")
        return { "allocator_timeout", "important", "Messages can't be sent yet",
                 "Getting a membership failed: the allocator did not answer." };
    if (status == "none")
        return { "no_membership", "important", "Messages can't be sent yet",
                 "This node has no messaging membership." };
    if (status == "requesting")
        return { "requesting", "activity", "Getting a membership", "Asked the allocator; waiting for its answer." };
    if (status == "waiting_chain")
        return { "waiting_chain", "activity", "Membership on its way", "Registered; waiting for the chain to confirm it." };
    return { "", "none", "", "" };   // active
}

bool known(const std::string& s)
{
    return s == "none" || s == "requesting" || s == "waiting_chain" || s == "active" || s == "failed";
}

} // namespace

void RlnNotifyStubImpl::onContextReady()
{
    // Simulated: the allocator timed out while this module started, before
    // anyone listened. The event goes unheard; a reader still sees it.
    set("failed", "rln.membership.get");
}

std::string RlnNotifyStubImpl::stateJson() const
{
    const Words w = wordsFor(m_status);
    const nlohmann::json state{
        {"status", m_status},
        {"reason", w.reason},
        {"intent", m_intent},
        {"network", "logos.test"},
        {"notify", w.notify},
        {"title", w.title},
        {"body", w.body},
        {"label", "Get a membership"},
        {"params", {{"network", "logos.test"}, {"reason", w.reason}}},
    };
    return state.dump();
}

void RlnNotifyStubImpl::set(const std::string& status, const std::string& intent)
{
    m_status = status;
    m_intent = intent;
    membershipStateChanged(stateJson());
}

std::string RlnNotifyStubImpl::getMembershipState()
{
    return stateJson();
}

std::string RlnNotifyStubImpl::simulate(const std::string& status)
{
    if (!known(status)) return R"({"error":"unknown status"})";
    set(status, "rln.membership.get");
    return stateJson();
}

std::string RlnNotifyStubImpl::simulateIntent(const std::string& intent)
{
    set("failed", intent);
    return stateJson();
}

std::string RlnNotifyStubImpl::postOwnNotification()
{
    const Words w = wordsFor("failed");
    const nlohmann::json params{
        {"title", w.title},
        {"body", w.body},
        {"level", "warning"},
        {"important", true},
        {"tag", "rln-membership-own"},
        {"action", {{"label", "Get a membership"},
                    {"intent", "rln.membership.get"},
                    {"params", {{"network", "logos.test"}}}}},
    };
    modules().bind_intents("intents_module").requestAsyncResult(
        "basecamp.notifications.post", params.dump(),
        [](logos::AsyncResult<std::string>) {}, 10000);
    return R"({"ok":true,"sent":"basecamp.notifications.post"})";
}
