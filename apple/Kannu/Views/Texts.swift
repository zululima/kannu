import KannuCore
import SwiftUI

extension KannuError {
    var text: LocalizedStringKey {
        switch self {
        case .storageBusy: "Another copy of Kannu is using the same storage. Close it and try again."
        case .invalidMemberReference: "That is not a public key. Paste an npub."
        case .invalidSecretKey: "That is not a secret key. It starts with nsec1."
        case .accountAlreadyOnDevice: "This key is already on this device."
        case .notReady: "Kannu is still catching up. Try again in a moment."
        case .microphoneDenied:
            "Kannu may not use the microphone. Allow it in the system's privacy settings, then join again."
        case .screenRecordingDenied:
            "Kannu may not record the screen. Allow it in the system's privacy settings, then share again."
        case .other(let details): "Something went wrong: \(details)"
        }
    }
}

extension ChatTitle {
    var text: Text {
        switch self {
        case .named(let name): Text(verbatim: name)
        case .unnamedGroup(let memberCount?): Text("Group of \(memberCount)")
        case .unnamedGroup(nil): Text("Unnamed group")
        case .unavailable: Text("Chat unavailable")
        }
    }
}

extension ChatMessage.Content {
    var text: Text {
        switch self {
        case .text(let text): Text(verbatim: text)
        case .deleted: Text("This message was deleted.")
        case .system(let event): event.text
        }
    }
}

extension ChatMessage.SystemEvent {
    var text: Text {
        switch (kind, actorName, subjectName) {
        case (.memberAdded, let actor?, let subject?): Text("\(actor) added \(subject).")
        case (.memberAdded, _, let subject?): Text("\(subject) joined.")
        case (.memberRemoved, let actor?, let subject?): Text("\(actor) removed \(subject).")
        case (.memberRemoved, _, let subject?): Text("\(subject) was removed.")
        case (.memberLeft, let actor?, _), (.memberLeft, _, let actor?): Text("\(actor) left.")
        case (.groupRenamed, _, _):
            if let groupName { Text("The group is now called \(groupName).") } else { Text("The group was renamed.") }
        default: Text("The group changed.")
        }
    }
}

extension MemberOutcome.Status {
    var text: LocalizedStringKey {
        switch self {
        case .added: "Added."
        case .notReachable: "Has not set up Kannu or another Marmot app yet."
        case .needsAppUpdate: "Needs to update their app first."
        case .noInboxRelay: "Has no relay that takes invitations."
        case .lookupIncomplete: "Could not be looked up right now. Try again."
        }
    }
}

extension MemberEntry.Problem {
    var text: LocalizedStringKey {
        switch self {
        case .notAKey: "That is not a public key. Paste an npub."
        case .isYourself: "That is your own key."
        case .alreadyListed: "That key is already on the list."
        }
    }
}

extension VoiceRoomModel.Participant {
    var displayName: String {
        if isOwnAccount { return String(localized: "You, on another device") }
        return name ?? String(localized: "A member")
    }
}

extension CallLinkState {
    var text: LocalizedStringKey {
        switch self {
        case .connecting: "Connecting"
        case .connected: "Connected"
        case .failed: "Could not connect"
        }
    }

    var symbol: String {
        switch self {
        case .connecting: "ellipsis"
        case .connected: "checkmark"
        case .failed: "exclamationmark.triangle"
        }
    }
}

extension AccountSetupState {
    var text: LocalizedStringKey {
        switch self {
        case .recoveryRequired: "Kannu could not publish your account to the relays. Check the connection and restart Kannu."
        default: "Publishing your account to the relays. Others can invite you once this is done."
        }
    }
}

extension SignInProgress.StepKind {
    var text: LocalizedStringKey {
        switch self {
        case .profile: "Profile"
        case .follows: "Follow list"
        case .relays: "Relays"
        case .inboxRelays: "Inbox relays"
        case .deviceNotice: "Chats on this device"
        case .keyPackage: "Key for invitations"
        }
    }
}

extension SignInProgress.Problem {
    var text: LocalizedStringKey {
        switch self {
        case .missing: "Nothing was found on the relays."
        case .unreachable: "A relay did not answer."
        case .refused: "A relay refused."
        case .invalid: "What was found cannot be used."
        case .other: "The check did not finish."
        }
    }
}

extension SignInProgress.Action {
    var text: LocalizedStringKey {
        switch self {
        case .retry: "Try again"
        case .continueWithout: "Continue without"
        case .useRecommendedRelays: "Use Kannu's relays"
        case .continueAnyway: "Continue"
        }
    }

    func command(for step: SignInProgress.StepKind) -> SignInCommand {
        switch self {
        case .retry: .retry(step)
        case .continueWithout: .continueWithout(step)
        case .useRecommendedRelays: .useRecommendedRelays(step)
        case .continueAnyway: .acknowledgeDeviceNotice
        }
    }
}

extension View {
    func errorAlert(_ error: Binding<KannuError?>) -> some View {
        alert(
            "Kannu", isPresented: Binding(get: { error.wrappedValue != nil }, set: { if !$0 { error.wrappedValue = nil } }),
            presenting: error.wrappedValue
        ) { _ in
            Button("OK") {}
        } message: { error in
            Text(error.text)
        }
    }
}

enum Clipboard {
    static func copy(_ text: String) {
        #if os(macOS)
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(text, forType: .string)
        #else
        UIPasteboard.general.string = text
        #endif
    }
}
