#include "conversationmodel.h"

#include <QVariantMap>

ConversationModel::ConversationModel(QObject* parent)
    : QObject(parent)
    , m_round(0)
    , m_status("klar")
    , m_currentAgentIndex(-1)
{
}

void ConversationModel::addUserMessage(const QString& text)
{
    if (text.isEmpty())
        return;
    QVariantMap message;
    message.insert("role", "user");
    message.insert("text", text);
    m_messages.append(message);
    emit changed();
}

void ConversationModel::addChunk(const QString& text)
{
    if (m_currentAgentIndex < 0) {
        QVariantMap message;
        message.insert("role", "agent");
        message.insert("text", "");
        m_messages.append(message);
        m_currentAgentIndex = m_messages.size() - 1;
    }
    m_lastText += text;
    QVariantMap message = m_messages.at(m_currentAgentIndex).toMap();
    message.insert("text", m_lastText);
    m_messages[m_currentAgentIndex] = message;
    emit changed();
}

void ConversationModel::startRound()
{
    ++m_round;
    m_lastText.clear();
    m_currentAgentIndex = -1;
    m_status = "kører";
    emit changed();
}

void ConversationModel::endRound()
{
    m_status = "klar";
    emit changed();
}

QString ConversationModel::lastText() const
{
    return m_lastText;
}

QVariantList ConversationModel::messages() const
{
    return m_messages;
}

int ConversationModel::round() const
{
    return m_round;
}

QString ConversationModel::status() const
{
    return m_status;
}
