#include "terminalpolicy.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringList>

static bool harOutput(const QJsonObject& update)
{
    if (update.contains("rawOutput") && !update.value("rawOutput").isNull())
        return true;
    return update.value("content").toArray().size() > 0;
}

static bool harNoegler(const QJsonObject& object, const QStringList& expected)
{
    if (object.size() != expected.size())
        return false;
    for (int i = 0; i < expected.size(); ++i) {
        if (!object.contains(expected.at(i)))
            return false;
    }
    return true;
}

TerminalPolicy::TerminalPolicy()
    : m_approvedRoot(QDir::homePath())
{
}

void TerminalPolicy::setApprovedRoot(const QString& path)
{
    m_approvedRoot = path;
}

QString TerminalPolicy::approvedRoot() const
{
    return m_approvedRoot;
}

static bool harMt6858Compatible(const QString& compatible)
{
    QString normaliseret = compatible;
    normaliseret.replace('\0', '\n');
    normaliseret.replace('\r', '\n');
    const QStringList linjer = normaliseret.split('\n', QString::SkipEmptyParts);
    for (int i = 0; i < linjer.size(); ++i) {
        if (linjer.at(i).trimmed().compare(QString::fromLatin1("mediatek,MT6858"),
                                           Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

bool TerminalPolicy::exactDevice(const QString& model, const QString& osId, const QString& abi)
{
    QJsonObject identitet;
    identitet.insert("model", model);
    identitet.insert("os_id", osId);
    identitet.insert("abi", abi);
    return exactDevice(identitet);
}

bool TerminalPolicy::exactDevice(const QJsonObject& identitet)
{
    const QString model = identitet.value("model").toString().trimmed();
    const QString normaliseretAbi = identitet.value("abi").toString().trimmed().toLower();
    const bool markedsfoertModel = model == QString::fromUtf8("Jolla Phone 2026");
    const bool maaltModel = model == QString::fromLatin1("MT6858")
        && identitet.value("brand").toString().trimmed() == QString::fromLatin1("Jolla")
        && identitet.value("device").toString().trimmed() == QString::fromLatin1("JP2601")
        && identitet.value("manufacturer").toString().trimmed() == QString::fromLatin1("Jolla")
        && identitet.value("product_model").toString().trimmed() == QString::fromLatin1("JP2601")
        && identitet.value("hardware").toString().trimmed().compare(QString::fromLatin1("mt6858"),
                                                                    Qt::CaseInsensitive) == 0
        && harMt6858Compatible(identitet.value("compatible").toString());
    return (markedsfoertModel || maaltModel)
           && identitet.value("os_id").toString().trimmed().toLower() == "sailfishos"
           && (normaliseretAbi.startsWith("aarch64") || normaliseretAbi.startsWith("arm64"));
}

bool TerminalPolicy::commandAllowed(const QString& command)
{
    static const QStringList allowed = QStringList()
        << "pwd"
        << "ls"
        << "git status"
        << "git status --short"
        << "git log"
        << "git log --oneline"
        << "git log -1"
        << "gh pr list"
        << "gh issue list"
        << "gh repo view"
        << "gh run list";
    return allowed.contains(command);
}

QString TerminalPolicy::toolName(const QJsonObject& toolCall)
{
    QString name = toolCall.value("_meta").toObject().value("tool_name").toString();
    if (name.isEmpty())
        name = toolCall.value("name").toString();
    return name;
}

bool TerminalPolicy::pathAllowed(const QString& path) const
{
    if (path.isEmpty() || !QDir::isAbsolutePath(path))
        return false;
    for (int i = 0; i < path.size(); ++i) {
        if (path.at(i).unicode() < 32 || path.at(i).unicode() == 127)
            return false;
    }
    QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.isSymLink())
        return false;
    const QString canonicalPath = info.canonicalFilePath();
    const QString canonicalRoot = QFileInfo(m_approvedRoot).canonicalFilePath();
    if (canonicalPath.isEmpty() || canonicalRoot.isEmpty())
        return false;
    const QString rootPrefix = canonicalRoot.endsWith('/')
                               ? canonicalRoot : canonicalRoot + '/';
    if (!canonicalPath.startsWith(rootPrefix))
        return false;
    const QString relative = canonicalPath.mid(rootPrefix.size());
    const QStringList components = relative.split('/', QString::SkipEmptyParts);
    for (int i = 0; i < components.size(); ++i) {
        const QString component = components.at(i);
        if (component.startsWith('.'))
            return false;
        const QString lower = component.toLower();
        if (lower.contains("token") || lower.contains("secret")
            || lower.contains("credential") || lower.contains("id_rsa")
            || lower.endsWith(".pem") || lower.endsWith(".key")
            || lower.startsWith(".env"))
            return false;
    }
    QString current = canonicalRoot;
    for (int i = 0; i < components.size(); ++i) {
        current += '/' + components.at(i);
        if (QFileInfo(current).isSymLink())
            return false;
    }
    return true;
}

bool TerminalPolicy::validateToolCall(const QJsonObject& toolCall, QString& reason) const
{
    if (toolCall.value("toolCallId").toString().trimmed().isEmpty()) {
        reason = "tool call mangler toolCallId";
        return false;
    }
    const QString name = toolName(toolCall);
    const QString kind = toolCall.value("kind").toString();
    const QJsonObject raw = toolCall.value("rawInput").toObject();
    if (name == "bash") {
        if (kind != "execute" || raw.isEmpty()
            || !raw.value("command").isString()
            || !commandAllowed(raw.value("command").toString())) {
            reason = "bash-kommando er ikke i read-only-allowlisten";
            return false;
        }
        if (raw.size() < 1 || raw.size() > 2
            || (raw.contains("description") && !raw.value("description").isString())) {
            reason = "bash rawInput har uventede felter";
            return false;
        }
    } else if (name == "read_file") {
        if (kind != "read" || !harNoegler(raw, QStringList() << "filePath" << "offset" << "limit")
            || !raw.value("filePath").isString()
            || !pathAllowed(raw.value("filePath").toString())
            || !raw.value("limit").isDouble()
            || raw.value("limit").toInt() <= 0 || raw.value("limit").toInt() > 2000
            || (!raw.value("offset").isNull() && !raw.value("offset").isUndefined()
                && (!raw.value("offset").isDouble() || raw.value("offset").toInt() < 0))) {
            reason = "read_file har ugyldig sti, offset eller limit";
            return false;
        }
    } else {
        reason = "uventet værktøj i read-only-politikken: " + name;
        return false;
    }
    if (harOutput(toolCall)) {
        reason = "tool call har output før tilladelse";
        return false;
    }
    return true;
}

bool TerminalPolicy::validatePermission(const QJsonObject& toolCall, const QJsonObject& params,
                                        const QString& sessionId, QString& optionId,
                                        QString& reason) const
{
    if (!validateToolCall(toolCall, reason))
        return false;
    if (sessionId.trimmed().isEmpty()
        || params.value("sessionId").toString() != sessionId
        || !harNoegler(params, QStringList() << "sessionId" << "toolCall" << "options")) {
        reason = "tilladelsen har forkert session eller uventede felter";
        return false;
    }
    const QJsonObject request = params.value("toolCall").toObject();
    if (!harNoegler(request, QStringList() << "toolCallId")
        || request.value("toolCallId").toString() != toolCall.value("toolCallId").toString()) {
        reason = "tilladelsen er ikke sparse og korreleret med det oprindelige tool call";
        return false;
    }
    const QJsonArray options = params.value("options").toArray();
    for (int i = 0; i < options.size(); ++i) {
        const QJsonObject option = options.at(i).toObject();
        if (option.value("optionId").toString() == "allow_once"
            && option.value("kind").toString() == "allow_once") {
            optionId = "allow_once";
            return true;
        }
    }
    reason = "allow_once mangler";
    return false;
}

bool TerminalPolicy::validateUpdate(const QJsonObject& initial, const QJsonObject& update,
                                    bool permissionAnswered, QString& reason) const
{
    if (update.value("sessionUpdate").toString() != "tool_call_update"
        || update.value("toolCallId").toString() != initial.value("toolCallId").toString()) {
        reason = "tool-opdatering korrelerer ikke med det oprindelige kald";
        return false;
    }
    if (update.contains("kind")
        && update.value("kind").toString() != initial.value("kind").toString()) {
        reason = "tool-opdatering ændrer kind";
        return false;
    }
    if (!toolName(update).isEmpty() && toolName(update) != toolName(initial)) {
        reason = "tool-opdatering ændrer værktøjsnavn";
        return false;
    }
    if (update.contains("rawInput") && !update.value("rawInput").isNull()
        && update.value("rawInput").toObject() != initial.value("rawInput").toObject()) {
        reason = "tool-opdatering ændrer rawInput";
        return false;
    }
    if (harOutput(update) && !permissionAnswered) {
        reason = "output kom før allow_once";
        return false;
    }
    const QString status = update.value("status").toString();
    if (status == "failed") {
        reason = "tool call fejlede";
        return false;
    }
    if (status == "completed" && !permissionAnswered) {
        reason = "tool call blev completed før allow_once";
        return false;
    }
    if (status != "in_progress" && status != "completed") {
        reason = "uventet tool-status: " + status;
        return false;
    }
    if (status == "completed") {
        const QJsonObject raw = update.value("rawOutput").toObject();
        if (toolName(initial) == "bash"
            && (!raw.value("stdout").isString() || !raw.value("stderr").isString())) {
            reason = "bash completed mangler stdout eller stderr";
            return false;
        }
        if (toolName(initial) == "read_file"
            && (raw.value("filePath").toString()
                    != initial.value("rawInput").toObject().value("filePath").toString()
                || !raw.value("content").isString())) {
            reason = "read_file completed mangler korrekt sti eller indhold";
            return false;
        }
    }
    return true;
}
