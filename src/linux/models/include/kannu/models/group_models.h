#pragma once

#include <QVariantList>

#include <functional>
#include <memory>

#include "kannu/chat_service.h"
#include "kannu/models/rows.h"
#include "kannu/models/view_model.h"

namespace kannu::models {

// The list of people being added to a group, typed or pasted as npubs.
class MemberEntry final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("A group model makes it")
    Q_PROPERTY(QString reference READ reference WRITE setReference NOTIFY referenceChanged)
    Q_PROPERTY(kannu::models::RowList* members READ members CONSTANT)
    Q_PROPERTY(KannuEnums::MemberProblem problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(bool hasPendingReference READ hasPendingReference NOTIFY referenceChanged)

public:
    MemberEntry(Account account, std::shared_ptr<ChatService> service, QObject* parent = nullptr);

    QString reference() const { return reference_; }
    void setReference(const QString& reference);
    RowList* members() { return &members_; }
    const std::vector<Member>& memberList() const { return members_.rows(); }
    KannuEnums::MemberProblem problem() const { return problem_; }
    bool hasPendingReference() const { return !reference_.trimmed().isEmpty(); }

    // Moves the typed reference into the list.
    Q_INVOKABLE void add();
    // Then tells whether it could: false when the reference is not a key that can be added.
    void add(std::function<void(bool)> done);
    Q_INVOKABLE void remove(const QString& memberId);

signals:
    void referenceChanged();
    void problemChanged();
    void membersChanged();

private:
    void setProblem(KannuEnums::MemberProblem problem);

    Account account_;
    std::shared_ptr<ChatService> service_;
    QString reference_;
    MemberRows members_;
    KannuEnums::MemberProblem problem_ = KannuEnums::MemberProblem::None;
};

class NewGroupModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(kannu::models::MemberEntry* entry READ entry CONSTANT)
    Q_PROPERTY(bool isCreating READ isCreating NOTIFY stateChanged)
    Q_PROPERTY(bool canCreate READ canCreate NOTIFY stateChanged)
    // Set once the group exists.
    Q_PROPERTY(QString createdGroupId READ createdGroupId NOTIFY stateChanged)
    // The named accounts that could not be added, each a map of memberId, npub and status
    // (OutcomeStatus).
    Q_PROPERTY(QVariantList notAdded READ notAdded NOTIFY stateChanged)
    // The group exists and everyone named was added: nothing is left to read on the screen.
    Q_PROPERTY(bool isDone READ isDone NOTIFY stateChanged)

public:
    NewGroupModel(Account account, std::shared_ptr<ChatService> service,
                  QObject* parent = nullptr);

    QString name() const { return name_; }
    void setName(const QString& name);
    MemberEntry* entry() { return &entry_; }
    bool isCreating() const { return isCreating_; }
    bool canCreate() const { return !isCreating_ && !name_.trimmed().isEmpty(); }
    QString createdGroupId() const { return createdGroupId_; }
    QVariantList notAdded() const { return notAdded_; }
    bool isDone() const { return !createdGroupId_.isEmpty() && notAdded_.isEmpty(); }

    Q_INVOKABLE void create();

signals:
    void nameChanged();
    void stateChanged();

private:
    Account account_;
    std::shared_ptr<ChatService> service_;
    MemberEntry entry_;
    QString name_;
    bool isCreating_ = false;
    QString createdGroupId_;
    QVariantList notAdded_;
};

class InviteModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    Q_PROPERTY(kannu::models::MemberEntry* entry READ entry CONSTANT)
    Q_PROPERTY(bool isInviting READ isInviting NOTIFY stateChanged)
    Q_PROPERTY(bool canInvite READ canInvite NOTIFY stateChanged)
    Q_PROPERTY(QVariantList notAdded READ notAdded NOTIFY stateChanged)
    // Everyone named was invited.
    Q_PROPERTY(bool isDone READ isDone NOTIFY stateChanged)

public:
    InviteModel(Account account, std::string groupId, std::shared_ptr<ChatService> service,
                QObject* parent = nullptr);

    MemberEntry* entry() { return &entry_; }
    bool isInviting() const { return isInviting_; }
    bool canInvite() const;
    QVariantList notAdded() const { return notAdded_; }
    bool isDone() const { return isDone_; }

    Q_INVOKABLE void invite();

signals:
    void stateChanged();

private:
    Account account_;
    std::string groupId_;
    std::shared_ptr<ChatService> service_;
    MemberEntry entry_;
    bool isInviting_ = false;
    bool isDone_ = false;
    QVariantList notAdded_;
};

}  // namespace kannu::models
