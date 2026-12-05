import KannuCore
import SwiftUI

/// The group's voice room, above its messages.
struct VoiceRoomBar: View {
    let voice: VoiceRoomModel
    let groupID: String

    private var isHere: Bool { voice.joinedGroupID == groupID }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Label("Voice room", systemImage: "waveform")
                    .font(.headline)
                Spacer()
                if isHere {
                    VoiceRoomControls(voice: voice)
                } else {
                    Button("Join") {
                        Task { await voice.join(groupID: groupID) }
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(voice.isJoining)
                }
            }
            if isHere {
                if voice.participants.isEmpty {
                    Text("Nobody else is here yet.")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                }
                ForEach(voice.participants) { participant in
                    ParticipantRow(participant: participant)
                }
            } else {
                if let seen = voice.seen[groupID] {
                    Text("In the room: \(seen.map(\.displayName).formatted(.list(type: .and)))")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                }
                if voice.joinedGroupID != nil {
                    Text("Joining here leaves the voice room you are in.")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                }
            }
        }
        .padding(.horizontal)
        .padding(.vertical, 8)
        .background(.bar)
    }
}

/// Mute and leave, wherever the room the device is in is shown.
struct VoiceRoomControls: View {
    let voice: VoiceRoomModel

    var body: some View {
        HStack {
            Button(voice.isMuted ? "Unmute" : "Mute", systemImage: voice.isMuted ? "mic.slash.fill" : "mic.fill") {
                Task { await voice.setMuted(!voice.isMuted) }
            }
            .labelStyle(.iconOnly)
            .tint(voice.isMuted ? .red : nil)
            Button("Leave", role: .destructive) {
                Task { await voice.leave() }
            }
        }
        .buttonStyle(.bordered)
    }
}

private struct ParticipantRow: View {
    let participant: VoiceRoomModel.Participant

    var body: some View {
        HStack {
            Text(verbatim: participant.displayName)
            Spacer()
            if let link = participant.link {
                Label(link.text, systemImage: link.symbol)
                    .font(.footnote)
                    .foregroundStyle(link == .failed ? AnyShapeStyle(.red) : AnyShapeStyle(.secondary))
            }
        }
    }
}
