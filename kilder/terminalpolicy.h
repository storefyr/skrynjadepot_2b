#ifndef TERMINALPOLICY_H
#define TERMINALPOLICY_H

#include <QJsonObject>
#include <QString>

class TerminalPolicy
{
public:
    TerminalPolicy();

    void setApprovedRoot(const QString& path);
    QString approvedRoot() const;

    static bool exactDevice(const QString& model, const QString& osId, const QString& abi);
    static bool exactDevice(const QJsonObject& identitet);
    static bool commandAllowed(const QString& command);
    static QString toolName(const QJsonObject& toolCall);

    bool pathAllowed(const QString& path) const;
    bool validateToolCall(const QJsonObject& toolCall, QString& reason) const;
    bool validatePermission(const QJsonObject& toolCall, const QJsonObject& params,
                            const QString& sessionId, QString& optionId, QString& reason) const;
    bool validateUpdate(const QJsonObject& initial, const QJsonObject& update,
                        bool permissionAnswered, QString& reason) const;

private:
    QString m_approvedRoot;
};

#endif
