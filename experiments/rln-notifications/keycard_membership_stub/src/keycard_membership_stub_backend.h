#pragma once

#include "rep_keycard_membership_stub_source.h"
#include "logos_module_context.h"

#include <QString>

// Prototype stub: answers rln.membership.get so the chooser lists two apps.
// It does nothing with a Keycard: it shows who asked and for which network.
class KeycardMembershipStubBackend : public KeycardMembershipStubSimpleSource,
                                     public LogosModuleContext
{
public:
    // intents_module's delivery (the generated glue lets no one else call it).
    QString deliver(const QString& dispatch, const QString& intent,
                    const QString& paramsJson, const QString& requester);
};
