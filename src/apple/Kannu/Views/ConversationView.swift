import KannuCore
import SwiftUI

struct ConversationView: View {
    let service: any ChatService
    let voice: VoiceRoomModel
    @State private var model: ConversationModel
    @State private var showsInvite = false

    init(account: Account, groupID: String, service: any ChatService, voice: VoiceRoomModel) {
        self.service = service
        self.voice = voice
        _model = State(initialValue: ConversationModel(account: account, groupID: groupID, service: service))
    }

    var body: some View {
        @Bindable var model = model
        ScrollView {
            LazyVStack(spacing: 8) {
                ForEach(model.conversation?.messages ?? []) { message in
                    MessageRow(message: message)
                        .onAppear {
                            Task { await model.appeared(message) }
                        }
                }
            }
            .padding()
        }
        .defaultScrollAnchor(.bottom)
        .overlay {
            if model.conversation == nil { ProgressView() }
        }
        .safeAreaInset(edge: .top) {
            if model.conversation?.isInvitation == false {
                VStack(spacing: 0) {
                    VoiceRoomBar(voice: voice, groupID: model.groupID)
                    if voice.joinedGroupID == model.groupID, let peer = voice.shownScreen {
                        SharedScreen(voice: voice, peer: peer)
                    }
                }
            }
        }
        .safeAreaInset(edge: .bottom) { composer }
        .navigationTitle(model.conversation?.title.text ?? Text(verbatim: ""))
        #if os(iOS)
        .navigationBarTitleDisplayMode(.inline)
        #endif
        .toolbar {
            ToolbarItem(placement: .primaryAction) {
                Button("Invite", systemImage: "person.badge.plus") { showsInvite = true }
                    .disabled(model.conversation?.canInvite != true)
            }
        }
        .task { await model.observe() }
        .sheet(isPresented: $showsInvite) {
            InviteView(account: model.account, groupID: model.groupID, service: service)
        }
        .errorAlert($model.error)
    }

    private var composer: some View {
        @Bindable var model = model
        return HStack(alignment: .bottom) {
            TextField("Message", text: $model.draft, axis: .vertical)
                .textFieldStyle(.roundedBorder)
                .lineLimit(1...6)
                .onSubmit(send)
            Button("Send", systemImage: "arrow.up.circle.fill", action: send)
                .labelStyle(.iconOnly)
                .font(.title2)
                .disabled(!model.canSend)
                .keyboardShortcut(.return, modifiers: .command)
        }
        .padding(.horizontal)
        .padding(.vertical, 8)
        .background(.bar)
    }

    private func send() {
        Task { await model.send() }
    }
}

private struct MessageRow: View {
    let message: ChatMessage

    var body: some View {
        if case .system = message.content {
            message.content.text
                .font(.footnote)
                .foregroundStyle(.secondary)
                .frame(maxWidth: .infinity)
        } else {
            HStack {
                if message.isOwn { Spacer(minLength: 40) }
                VStack(alignment: message.isOwn ? .trailing : .leading, spacing: 2) {
                    if !message.isOwn {
                        Text(verbatim: message.senderName)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    message.content.text
                        .textSelection(.enabled)
                        .padding(.horizontal, 12)
                        .padding(.vertical, 8)
                        .background(
                            message.isOwn ? AnyShapeStyle(.tint.opacity(0.25)) : AnyShapeStyle(.quaternary),
                            in: .rect(cornerRadius: 14))
                    HStack(spacing: 4) {
                        Text(message.sentAt, format: .dateTime.hour().minute())
                        delivery
                    }
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                }
                if !message.isOwn { Spacer(minLength: 40) }
            }
        }
    }

    @ViewBuilder private var delivery: some View {
        switch message.delivery {
        case .pending: Image(systemName: "clock").accessibilityLabel("Sending")
        case .sent: Image(systemName: "checkmark").accessibilityLabel("Sent")
        case .failed:
            Label("Not sent", systemImage: "exclamationmark.circle").foregroundStyle(.red)
        case nil: EmptyView()
        }
    }
}
