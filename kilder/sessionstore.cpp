#include "sessionstore.h"

#include "konfiguration.h"

SessionStore::SessionStore()
{
}

void SessionStore::saveSessionId(const QString& id)
{
    Konfiguration::instance()->setSessionId(id);
}

QString SessionStore::sessionId() const
{
    return Konfiguration::instance()->sessionId();
}

void SessionStore::clear()
{
    Konfiguration::instance()->clearSessionId();
}

bool SessionStore::hasSessionId() const
{
    return Konfiguration::instance()->hasSessionId();
}
