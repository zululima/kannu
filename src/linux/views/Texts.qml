pragma Singleton
import QtQuick
import Kannu.Models

// Every text a person reads for a typed value of the view models, as Texts.swift has them on
// the Mac. The models give values; only here do they become words.
QtObject {
    function error(code, detail) {
        switch (code) {
        case Kannu.ErrorCode.StorageBusy:
            return qsTr("Another copy of Kannu is using the same storage. Close it and try again.")
        case Kannu.ErrorCode.InvalidMemberReference:
            return qsTr("That is not a public key. Paste an npub.")
        case Kannu.ErrorCode.InvalidSecretKey:
            return qsTr("That is not a secret key. It starts with nsec1.")
        case Kannu.ErrorCode.AccountAlreadyOnDevice:
            return qsTr("This key is already on this device.")
        case Kannu.ErrorCode.NotReady:
            return qsTr("Kannu is still catching up. Try again in a moment.")
        case Kannu.ErrorCode.MicrophoneUnavailable:
            return qsTr("Kannu found no microphone. Connect one, then join again.")
        case Kannu.ErrorCode.Other:
            return qsTr("Something went wrong: %1").arg(detail)
        }
        return ""
    }

    function link(state) {
        switch (state) {
        case Kannu.LinkState.Connecting:
            return qsTr("Connecting")
        case Kannu.LinkState.Connected:
            return qsTr("Connected")
        case Kannu.LinkState.Failed:
            return qsTr("Could not connect")
        }
        return ""
    }

    function participant(name, isOwnAccount) {
        if (isOwnAccount) return qsTr("You, on another device")
        return name || qsTr("A member")
    }

    // Who a device saw in a room it is not in: a list of {name, isOwnAccount}.
    function inTheRoom(seen) {
        const names = seen.map(each => participant(each.name, each.isOwnAccount))
        const listed = names.length < 2
                       ? names.join("")
                       : qsTr("%1 and %2").arg(names.slice(0, -1).join(", ")).arg(names[names.length - 1])
        return qsTr("In the room: %1").arg(listed)
    }

    function title(kind, name, memberCount) {
        switch (kind) {
        case Kannu.TitleKind.Named:
            return name
        case Kannu.TitleKind.UnnamedGroup:
            return memberCount >= 0 ? qsTr("Group of %n", "", memberCount) : qsTr("Unnamed group")
        }
        return qsTr("Chat unavailable")
    }

    function content(kind, text, systemKind, actor, subject, groupName) {
        switch (kind) {
        case Kannu.ContentKind.Text:
            return text
        case Kannu.ContentKind.Deleted:
            return qsTr("This message was deleted.")
        }
        return systemEvent(systemKind, actor, subject, groupName)
    }

    function systemEvent(kind, actor, subject, groupName) {
        switch (kind) {
        case Kannu.SystemEventKind.MemberAdded:
            if (actor && subject) return qsTr("%1 added %2.").arg(actor).arg(subject)
            if (subject) return qsTr("%1 joined.").arg(subject)
            break
        case Kannu.SystemEventKind.MemberRemoved:
            if (actor && subject) return qsTr("%1 removed %2.").arg(actor).arg(subject)
            if (subject) return qsTr("%1 was removed.").arg(subject)
            break
        case Kannu.SystemEventKind.MemberLeft:
            if (actor || subject) return qsTr("%1 left.").arg(actor || subject)
            break
        case Kannu.SystemEventKind.GroupRenamed:
            return groupName ? qsTr("The group is now called %1.").arg(groupName)
                             : qsTr("The group was renamed.")
        }
        return qsTr("The group changed.")
    }

    function preview(kind, text, systemKind, actor, subject, groupName, senderName, isOwn) {
        const shown = content(kind, text, systemKind, actor, subject, groupName)
        if (kind !== Kannu.ContentKind.Text) return shown
        if (isOwn) return qsTr("You: %1").arg(shown)
        if (senderName) return qsTr("%1: %2").arg(senderName).arg(shown)
        return shown
    }

    function outcome(status) {
        switch (status) {
        case Kannu.OutcomeStatus.Added:
            return qsTr("Added.")
        case Kannu.OutcomeStatus.NotReachable:
            return qsTr("Has not set up Kannu or another Marmot app yet.")
        case Kannu.OutcomeStatus.NeedsAppUpdate:
            return qsTr("Needs to update their app first.")
        case Kannu.OutcomeStatus.NoInboxRelay:
            return qsTr("Has no relay that takes invitations.")
        }
        return qsTr("Could not be looked up right now. Try again.")
    }

    function memberProblem(problem) {
        switch (problem) {
        case Kannu.MemberProblem.NotAKey:
            return qsTr("That is not a public key. Paste an npub.")
        case Kannu.MemberProblem.IsYourself:
            return qsTr("That is your own key.")
        case Kannu.MemberProblem.AlreadyListed:
            return qsTr("That key is already on the list.")
        }
        return ""
    }

    function setup(state) {
        if (state === Kannu.SetupState.RecoveryRequired)
            return qsTr("Kannu could not publish your account to the relays. Check the connection and restart Kannu.")
        return qsTr("Publishing your account to the relays. Others can invite you once this is done.")
    }

    function step(kind) {
        switch (kind) {
        case Kannu.SignInStep.Profile:
            return qsTr("Profile")
        case Kannu.SignInStep.Follows:
            return qsTr("Follow list")
        case Kannu.SignInStep.Relays:
            return qsTr("Relays")
        case Kannu.SignInStep.InboxRelays:
            return qsTr("Inbox relays")
        case Kannu.SignInStep.DeviceNotice:
            return qsTr("Chats on this device")
        }
        return qsTr("Key for invitations")
    }

    function status(value) {
        switch (value) {
        case Kannu.SignInStatus.Pending:
            return qsTr("Waiting")
        case Kannu.SignInStatus.Checking:
            return qsTr("Checking")
        case Kannu.SignInStatus.Passed:
            return qsTr("Done")
        case Kannu.SignInStatus.NeedsInput:
            return qsTr("Needs your answer")
        case Kannu.SignInStatus.Failed:
            return qsTr("Failed")
        }
        return qsTr("Skipped")
    }

    function signInProblem(problem) {
        switch (problem) {
        case Kannu.SignInProblem.Missing:
            return qsTr("Nothing was found on the relays.")
        case Kannu.SignInProblem.Unreachable:
            return qsTr("A relay did not answer.")
        case Kannu.SignInProblem.Refused:
            return qsTr("A relay refused.")
        case Kannu.SignInProblem.Invalid:
            return qsTr("What was found cannot be used.")
        }
        return qsTr("The check did not finish.")
    }

    function action(value) {
        switch (value) {
        case Kannu.SignInAction.Retry:
            return qsTr("Try again")
        case Kannu.SignInAction.ContinueWithout:
            return qsTr("Continue without")
        case Kannu.SignInAction.UseRecommendedRelays:
            return qsTr("Use Kannu's relays")
        }
        return qsTr("Continue")
    }

    function otherDevices(found) {
        switch (found) {
        case Kannu.OtherDevices.Possible:
            return qsTr("Other sign-in records were found. They may belong to another installation or an earlier one.")
        case Kannu.OtherDevices.Unknown:
            return qsTr("Other sign-ins could not be checked.")
        }
        return qsTr("No other sign-in records were found on the relays that answered.")
    }

    function delivery(value) {
        switch (value) {
        case Kannu.Delivery.Pending:
            return qsTr("Sending")
        case Kannu.Delivery.Sent:
            return qsTr("Sent")
        case Kannu.Delivery.Failed:
            return qsTr("Not sent")
        }
        return ""
    }

    function time(date) {
        return date.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }

    // A time today, Yesterday, or else the date, for the chat list.
    function day(date) {
        const today = new Date()
        today.setHours(0, 0, 0, 0)
        if (date >= today) return time(date)
        const yesterday = new Date(today)
        yesterday.setDate(today.getDate() - 1)
        if (date >= yesterday) return qsTr("Yesterday")
        return date.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }
}
