import KannuCore
import SwiftUI

struct SignInView: View {
    @Bindable var model: SignInModel

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    ForEach(model.progress.steps) { step in
                        StepRow(step: step, isWorking: model.isWorking) { command in
                            Task { await model.perform(command) }
                        }
                    }
                } header: {
                    Text("Checking your key")
                } footer: {
                    Text("Kannu publishes nothing for this key before you approve it.")
                }
                if let proposal = model.progress.proposal {
                    proposalSection(proposal)
                }
                if let notice = deviceNotice {
                    Section("Chats on this device") {
                        Text(
                            "Signing in alone does not restore your existing chats or messages. If you use another device, keep its app and data until you have checked your chats here."
                        )
                        Text(notice)
                            .foregroundStyle(.secondary)
                    }
                }
            }
            .formStyle(.grouped)
            .navigationTitle("Sign in")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") {
                        Task { await model.cancel() }
                    }
                    .disabled(model.isWorking)
                }
            }
        }
        .task { await model.run() }
        .errorAlert($model.error)
    }

    private var deviceNotice: LocalizedStringKey? {
        guard model.progress.steps.contains(where: { $0.kind == .deviceNotice && $0.status == .needsInput }) else {
            return nil
        }
        return switch model.progress.otherDevices {
        case .possible: "Other sign-in records were found. They may belong to another installation or an earlier one."
        case .unknown: "Other sign-ins could not be checked."
        case .noneFound, nil: "No other sign-in records were found on the relays that answered."
        }
    }

    @ViewBuilder
    private func proposalSection(_ proposal: SignInProgress.Proposal) -> some View {
        Section {
            ForEach(proposal.relays, id: \.self) { relay in
                Text(verbatim: relay).font(.callout.monospaced())
            }
            if proposal.isInconclusive {
                Text(
                    "Not every relay answered, so a newer list of yours may exist somewhere. Approving replaces it at your own risk."
                )
                .foregroundStyle(.orange)
            }
            Button("Publish this list") {
                Task { await model.perform(.approveProposal) }
            }
            Button("Discard", role: .cancel) {
                Task { await model.perform(.discardProposal) }
            }
        } header: {
            Text(proposal.step == .inboxRelays ? "Proposed inbox relays" : "Proposed relays")
        }
        .disabled(model.isWorking)
    }
}

private struct StepRow: View {
    let step: SignInProgress.Step
    let isWorking: Bool
    let perform: (SignInCommand) -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text(step.kind.text)
                Spacer()
                status
            }
            ForEach(step.problems, id: \.self) { problem in
                Text(problem.text)
                    .font(.footnote)
                    .foregroundStyle(.secondary)
            }
            if step.status == .needsInput || step.status == .failed {
                HStack {
                    ForEach(step.actions, id: \.self) { action in
                        Button(action.text) { perform(action.command(for: step.kind)) }
                    }
                }
                .buttonStyle(.bordered)
                .disabled(isWorking)
            }
        }
    }

    @ViewBuilder private var status: some View {
        switch step.status {
        case .pending: Image(systemName: "circle").foregroundStyle(.tertiary)
        case .checking: ProgressView().controlSize(.small)
        case .passed: Image(systemName: "checkmark.circle.fill").foregroundStyle(.green)
        case .skipped: Image(systemName: "minus.circle").foregroundStyle(.secondary)
        case .needsInput: Image(systemName: "questionmark.circle.fill").foregroundStyle(.orange)
        case .failed: Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.red)
        }
    }
}
