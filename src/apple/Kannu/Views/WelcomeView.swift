import KannuCore
import SwiftUI

struct WelcomeView: View {
    let session: SessionModel
    @State private var secretKey = ""
    @State private var showsSignIn = false

    var body: some View {
        VStack(spacing: 20) {
            Spacer()
            Image(systemName: "bubble.left.and.bubble.right")
                .font(.system(size: 56))
                .foregroundStyle(.tint)
            Text("Kannu")
                .font(.largeTitle.bold())
            Text("Private chat for a small group. Your identity is a Nostr key that stays on this device.")
                .multilineTextAlignment(.center)
                .foregroundStyle(.secondary)
            Spacer()
            if showsSignIn {
                SecureField("Secret key (nsec1...)", text: $secretKey)
                    .textFieldStyle(.roundedBorder)
                    .textContentType(.password)
                    .autocorrectionDisabled()
                    .onSubmit(signIn)
                Button("Sign in", action: signIn)
                    .buttonStyle(.borderedProminent)
                    .disabled(secretKey.isEmpty || session.isWorking)
                Button("Back") {
                    secretKey = ""
                    showsSignIn = false
                }
            } else {
                Button("Create a new key") {
                    Task { await session.createAccount() }
                }
                .buttonStyle(.borderedProminent)
                .disabled(session.isWorking)
                Button("Sign in with an existing key") { showsSignIn = true }
                    .disabled(session.isWorking)
            }
            if session.isWorking { ProgressView() }
        }
        .controlSize(.large)
        .padding(24)
        .frame(maxWidth: 420)
    }

    private func signIn() {
        let key = secretKey
        secretKey = ""
        Task { await session.signIn(secretKey: key) }
    }
}
