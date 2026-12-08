import KannuCore
import SwiftUI

struct ChatsView: View {
    let account: Account
    let service: any ChatService
    let session: SessionModel
    @State private var list: ChatListModel
    @State private var voice: VoiceRoomModel
    @State private var selection: Chat.ID?
    @State private var showsNewGroup = false
    @State private var showsProfile = false

    init(account: Account, service: any ChatService, session: SessionModel) {
        self.account = account
        self.service = service
        self.session = session
        _list = State(initialValue: ChatListModel(account: account, service: service))
        _voice = State(initialValue: VoiceRoomModel(account: account, service: service))
    }

    var body: some View {
        @Bindable var list = list
        @Bindable var voice = voice
        NavigationSplitView {
            List(selection: $selection) {
                if let setup = session.pendingSetup {
                    Label(setup.text, systemImage: "arrow.triangle.2.circlepath")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                        .selectionDisabled()
                }
                if !list.invitations.isEmpty {
                    Section("Invitations") {
                        ForEach(list.invitations) { invitation in
                            InvitationRow(invitation: invitation, list: list)
                                .selectionDisabled()
                        }
                    }
                }
                Section {
                    ForEach(list.chats) { chat in
                        ChatRow(chat: chat).tag(chat.id)
                    }
                }
            }
            .overlay {
                if !list.isLoaded {
                    ProgressView()
                } else if list.chats.isEmpty && list.invitations.isEmpty {
                    ContentUnavailableView(
                        "No chats yet", systemImage: "bubble.left.and.bubble.right",
                        description: Text("Create a group, or give someone your public key so they can invite you."))
                }
            }
            .safeAreaInset(edge: .bottom) {
                if let groupID = voice.joinedGroupID {
                    HStack {
                        Button {
                            selection = groupID
                        } label: {
                            Label {
                                list.chats.first { $0.id == groupID }?.title.text ?? Text("Voice room")
                            } icon: {
                                Image(systemName: "waveform")
                            }
                            .lineLimit(1)
                        }
                        .buttonStyle(.plain)
                        Spacer()
                        VoiceRoomControls(voice: voice)
                    }
                    .padding(.horizontal)
                    .padding(.vertical, 8)
                    .background(.bar)
                }
            }
            .navigationTitle("Chats")
            .navigationSplitViewColumnWidth(min: 280, ideal: 320)
            .toolbar {
                ToolbarItem {
                    Button("Your key", systemImage: "person.crop.circle") { showsProfile = true }
                }
                ToolbarItem(placement: .primaryAction) {
                    Button("New group", systemImage: "square.and.pencil") { showsNewGroup = true }
                }
            }
        } detail: {
            if let selection {
                ConversationView(account: account, groupID: selection, service: service, voice: voice)
                    .id(selection)
            } else {
                ContentUnavailableView("Pick a chat", systemImage: "bubble.left")
            }
        }
        .task { await list.observe() }
        .task { await voice.observe() }
        .sheet(isPresented: $showsNewGroup) {
            NewGroupView(account: account, service: service) { selection = $0 }
        }
        .sheet(isPresented: $showsProfile) {
            ProfileView(account: account, pendingSetup: session.pendingSetup)
        }
        .errorAlert($list.error)
        .errorAlert($voice.error)
    }
}

private struct ChatRow: View {
    let chat: Chat

    var body: some View {
        HStack(alignment: .top) {
            VStack(alignment: .leading, spacing: 2) {
                chat.title.text
                    .font(.headline)
                    .lineLimit(1)
                if let preview = chat.preview {
                    previewText(preview)
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                        .lineLimit(2)
                }
            }
            Spacer()
            VStack(alignment: .trailing, spacing: 4) {
                if let preview = chat.preview {
                    Text(preview.sentAt, format: .relative(presentation: .named))
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                if chat.unreadCount > 0 {
                    Text(chat.unreadCount, format: .number)
                        .font(.caption.bold())
                        .padding(.horizontal, 6)
                        .padding(.vertical, 2)
                        .background(.tint, in: .capsule)
                        .foregroundStyle(.white)
                }
            }
        }
    }

    private func previewText(_ preview: Chat.Preview) -> Text {
        guard case .text = preview.content else { return preview.content.text }
        if preview.isOwn { return Text("You: \(preview.content.text)") }
        if let name = preview.senderName { return Text("\(name): \(preview.content.text)") }
        return preview.content.text
    }
}

private struct InvitationRow: View {
    let invitation: Chat
    let list: ChatListModel

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            invitation.title.text.font(.headline)
            HStack {
                Button("Accept") {
                    Task { await list.accept(invitation) }
                }
                .buttonStyle(.borderedProminent)
                Button("Decline", role: .destructive) {
                    Task { await list.decline(invitation) }
                }
                .buttonStyle(.bordered)
                if list.answering == invitation.id { ProgressView().controlSize(.small) }
            }
            .disabled(list.answering != nil)
        }
        .padding(.vertical, 2)
    }
}
