import KannuCore
import SwiftUI

struct NewGroupView: View {
    @State private var model: NewGroupModel
    @Environment(\.dismiss) private var dismiss
    let onCreated: (String) -> Void

    init(account: Account, service: any ChatService, onCreated: @escaping (String) -> Void) {
        _model = State(initialValue: NewGroupModel(account: account, service: service))
        self.onCreated = onCreated
    }

    var body: some View {
        @Bindable var model = model
        NavigationStack {
            Form {
                Section("Name") {
                    TextField("Group name", text: $model.name)
                }
                MemberEntrySection(entry: model.entry)
                NotAddedSection(outcomes: model.notAdded, members: model.entry.members)
            }
            .formStyle(.grouped)
            .navigationTitle("New group")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    if let groupID = model.createdGroupID {
                        Button("Done") { finish(groupID) }
                    } else {
                        Button("Create") {
                            Task { await model.create() }
                        }
                        .disabled(!model.canCreate)
                    }
                }
            }
            .disabled(model.isCreating)
            .onChange(of: model.createdGroupID) { _, groupID in
                // With everyone added there is nothing left to read on the sheet.
                if let groupID, model.notAdded.isEmpty { finish(groupID) }
            }
        }
        .frame(minWidth: 360, minHeight: 380)
        .errorAlert($model.error)
    }

    private func finish(_ groupID: String) {
        onCreated(groupID)
        dismiss()
    }
}

struct InviteView: View {
    @State private var model: InviteModel
    @Environment(\.dismiss) private var dismiss

    init(account: Account, groupID: String, service: any ChatService) {
        _model = State(initialValue: InviteModel(account: account, groupID: groupID, service: service))
    }

    var body: some View {
        @Bindable var model = model
        NavigationStack {
            Form {
                MemberEntrySection(entry: model.entry)
                NotAddedSection(outcomes: model.notAdded, members: model.entry.members)
            }
            .formStyle(.grouped)
            .navigationTitle("Invite")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Close") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Invite") {
                        Task { await model.invite() }
                    }
                    .disabled(!model.canInvite)
                }
            }
            .disabled(model.isInviting)
            .onChange(of: model.isDone) { _, isDone in
                if isDone { dismiss() }
            }
        }
        .frame(minWidth: 360, minHeight: 320)
        .errorAlert($model.error)
    }
}

private struct MemberEntrySection: View {
    @Bindable var entry: MemberEntry

    var body: some View {
        Section {
            ForEach(entry.members) { member in
                HStack {
                    Text(verbatim: member.npub)
                        .font(.callout.monospaced())
                        .lineLimit(1)
                        .truncationMode(.middle)
                    Spacer()
                    Button("Remove", systemImage: "minus.circle") { entry.remove(member) }
                        .labelStyle(.iconOnly)
                        .buttonStyle(.borderless)
                }
            }
            HStack {
                TextField("Public key (npub1...)", text: $entry.reference)
                    .autocorrectionDisabled()
                    #if os(iOS)
                    .textInputAutocapitalization(.never)
                    #endif
                    .onSubmit(add)
                Button("Add", action: add)
                    .disabled(!entry.hasPendingReference)
            }
            if let problem = entry.problem {
                Text(problem.text)
                    .font(.footnote)
                    .foregroundStyle(.red)
            }
        } header: {
            Text("People")
        } footer: {
            Text("Ask each person for their public key. They find it under Your key.")
        }
    }

    private func add() {
        Task { await entry.add() }
    }
}

private struct NotAddedSection: View {
    let outcomes: [MemberOutcome]
    let members: [Member]

    var body: some View {
        if !outcomes.isEmpty {
            Section("Not added") {
                ForEach(outcomes) { outcome in
                    VStack(alignment: .leading) {
                        Text(verbatim: members.first { $0.id == outcome.id }?.npub ?? outcome.id)
                            .font(.callout.monospaced())
                            .lineLimit(1)
                            .truncationMode(.middle)
                        Text(outcome.status.text)
                            .font(.footnote)
                            .foregroundStyle(.secondary)
                    }
                }
            }
        }
    }
}

struct ProfileView: View {
    let account: Account
    let pendingSetup: AccountSetupState?
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            Form {
                Section("Name") {
                    Text(verbatim: account.displayName)
                }
                Section {
                    Text(verbatim: account.npub)
                        .font(.callout.monospaced())
                        .textSelection(.enabled)
                    Button("Copy", systemImage: "doc.on.doc") { Clipboard.copy(account.npub) }
                    ShareLink(item: account.npub)
                } header: {
                    Text("Public key")
                } footer: {
                    Text("Give this key to the people who should be able to invite you. It is safe to share.")
                }
                if let pendingSetup {
                    Section {
                        Text(pendingSetup.text).foregroundStyle(.secondary)
                    }
                }
            }
            .formStyle(.grouped)
            .navigationTitle("Your key")
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
            }
        }
        .frame(minWidth: 360, minHeight: 320)
    }
}
