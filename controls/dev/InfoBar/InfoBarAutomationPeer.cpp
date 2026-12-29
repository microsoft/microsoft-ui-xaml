#include "pch.h"
#include "common.h"
#include "ResourceAccessor.h"
#include "InfoBarAutomationPeer.h"
#include <UIAutomationCore.h>
#include <UIAutomationCoreApi.h>

#include "InfoBarAutomationPeer.properties.cpp"

InfoBarAutomationPeer::InfoBarAutomationPeer(winrt::InfoBar const& owner) : ReferenceTracker(owner)
{
}

winrt::AutomationControlType InfoBarAutomationPeer::GetAutomationControlTypeCore()
{
    return winrt::AutomationControlType::StatusBar;
}

winrt::hstring InfoBarAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::InfoBar>();
}

void InfoBarAutomationPeer::RaiseOpenedEvent(winrt::InfoBarSeverity severity, wstring_view const& displayString)
{
    RaiseNotification(severity, displayString, L"InfoBarOpenedActivityId");
}

void InfoBarAutomationPeer::RaiseClosedEvent(winrt::InfoBarSeverity severity, wstring_view const& displayString)
{
    RaiseNotification(severity, displayString, L"InfoBarClosedActivityId");
}

void InfoBarAutomationPeer::RaiseNotification(winrt::InfoBarSeverity severity, wstring_view const& displayString, wstring_view const& activityId)
{
    const auto processing = GetProcessingForSeverity(severity);
    // The peer holds its InfoBar weakly, and XAML finds the window for the notification through the InfoBar. So keep both
    // alive: an app can remove the InfoBar and drop its last reference before the notification is raised.
    const auto raise = [strongThis = get_strong(), infoBar = GetInfoBar(), processing, displayString = winrt::hstring{ displayString }, activityId = winrt::hstring{ activityId }]()
    {
        // XAML can shut down on this thread before the callback runs. The peer is then disconnected and has no DispatcherQueue.
        if (strongThis->DispatcherQueue())
        {
            strongThis->RaiseNotificationEvent(winrt::Automation::Peers::AutomationNotificationKind::Other, processing, displayString, activityId);
        }
    };

    // An app often opens or closes the InfoBar while a click is still being handled, and focus moves at the end of that.
    // A screen reader then stops speaking a CurrentThenMostRecent notification, so raise it one turn later. ImportantAll
    // is not affected by focus, but it takes the same way so that all notifications keep their order.
    const auto dispatcherQueue = DispatcherQueue();
    if (!dispatcherQueue || !dispatcherQueue.TryEnqueue(raise))
    {
        raise();
    }
}

winrt::Peers::AutomationNotificationProcessing InfoBarAutomationPeer::GetProcessingForSeverity(winrt::InfoBarSeverity severity)
{
    winrt::Peers::AutomationNotificationProcessing processing = winrt::Peers::AutomationNotificationProcessing::CurrentThenMostRecent;

    if (severity == winrt::InfoBarSeverity::Error
        || severity == winrt::InfoBarSeverity::Warning)
    {
        processing = winrt::Peers::AutomationNotificationProcessing::ImportantAll;
    }

    return processing;
}

winrt::InfoBar InfoBarAutomationPeer::GetInfoBar()
{
    winrt::UIElement owner = Owner();
    return owner.as<winrt::InfoBar>();
}
