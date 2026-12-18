// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Derivation of ICommand that relays Execute and CanExecute
//      to provided events, or to a child ICommand.

#include "precomp.h"
#include "XamlUICommand.g.h"
#include "CommandingContainer.g.h"
#include "CanExecuteRequestedEventArgs.g.h"
#include "ExecuteRequestedEventArgs.g.h"
#include "VisualTreeHelper.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

_Check_return_ HRESULT XamlUICommand::CanExecuteImpl(_In_opt_ IInspectable* parameter, _Out_ BOOLEAN* returnValue)
{
    BOOLEAN canExecute = FALSE;
    
    CanExecuteRequestedEventSourceType* eventSource = nullptr;
    ctl::ComPtr<CanExecuteRequestedEventArgs> args;

    IFC_RETURN(ctl::make(&args));
    IFC_RETURN(args->put_Parameter(parameter));
    IFC_RETURN(args->put_CanExecute(TRUE));
    
#if WI_IS_FEATURE_PRESENT(Feature_CommandingImprovements)
    ctl::ComPtr<CommandingContainer> focusedCommandingContainer;
    IFC_RETURN(GetFocusedCommandingContainer(&focusedCommandingContainer));
    
    if (focusedCommandingContainer)
    {
        IFC_RETURN(args->put_CommandTarget(focusedCommandingContainer->GetCommandTargetNoRef()));
        IFC_RETURN(args->put_ListCommandTarget(focusedCommandingContainer->GetListCommandTargetNoRef()));
    }
#endif

    IFC_RETURN(GetCanExecuteRequestedEventSourceNoRef(&eventSource));
    ctl::ComPtr<IXamlUICommand> thisAsIXamlUICommand;
    IFC_RETURN(ctl::do_query_interface(thisAsIXamlUICommand, this));
    IFC_RETURN(eventSource->Raise(thisAsIXamlUICommand.Get(), args.Get()));

    IFC_RETURN(args->get_CanExecute(&canExecute));
    
    ctl::ComPtr<ICommand> childCommand;
    IFC_RETURN(get_Command(&childCommand));
    
    if (childCommand)
    {
        BOOLEAN childCommandCanExecute = FALSE;
        IFC_RETURN(childCommand->CanExecute(parameter, &childCommandCanExecute));
        canExecute = canExecute && childCommandCanExecute;
    }
    
    *returnValue = canExecute;
    return S_OK;
}

_Check_return_ HRESULT XamlUICommand::ExecuteImpl(_In_opt_ IInspectable* parameter)
{
    ExecuteRequestedEventSourceType* eventSource = nullptr;
    ctl::ComPtr<ExecuteRequestedEventArgs> args;

    IFC_RETURN(ctl::make(&args));
    IFC_RETURN(args->put_Parameter(parameter));
    
#if WI_IS_FEATURE_PRESENT(Feature_CommandingImprovements)
    ctl::ComPtr<CommandingContainer> focusedCommandingContainer;
    IFC_RETURN(GetFocusedCommandingContainer(&focusedCommandingContainer));
    
    if (focusedCommandingContainer)
    {
        IFC_RETURN(args->put_CommandTarget(focusedCommandingContainer->GetCommandTargetNoRef()));
        IFC_RETURN(args->put_ListCommandTarget(focusedCommandingContainer->GetListCommandTargetNoRef()));
    }
#endif

    IFC_RETURN(GetExecuteRequestedEventSourceNoRef(&eventSource));
    ctl::ComPtr<IXamlUICommand> thisAsIXamlUICommand;
    IFC_RETURN(ctl::do_query_interface(thisAsIXamlUICommand, this));
    IFC_RETURN(eventSource->Raise(thisAsIXamlUICommand.Get(), args.Get()));
    
    ctl::ComPtr<ICommand> childCommand;
    IFC_RETURN(get_Command(&childCommand));
    
    if (childCommand)
    {
        IFC_RETURN(childCommand->Execute(parameter));
    }
    
    return S_OK;
}

_Check_return_ HRESULT XamlUICommand::NotifyCanExecuteChangedImpl()
{
    CanExecuteChangedEventSourceType* eventSource = nullptr;

    IFC_RETURN(GetCanExecuteChangedEventSourceNoRef(&eventSource));
    ctl::ComPtr<IXamlUICommand> thisAsIXamlUICommand;
    IFC_RETURN(ctl::do_query_interface(thisAsIXamlUICommand, this));

    const bool wasRaisingCanExecuteChanged = m_isRaisingCanExecuteChanged;
    m_isRaisingCanExecuteChanged = true;
    auto restoreRaising = wil::scope_exit([this, wasRaisingCanExecuteChanged]()
    {
        m_isRaisingCanExecuteChanged = wasRaisingCanExecuteChanged;
    });

    IFC_RETURN(eventSource->Raise(thisAsIXamlUICommand.Get(), nullptr));

    return S_OK;
}

namespace DirectUI
{
    // Forwards the child Command's CanExecuteChanged to the XamlUICommand, which it holds weakly so the child command
    // does not keep it alive. It never unsubscribes itself: the XamlUICommand removes it from the child it added it to.
    class XamlUICommandChildCanExecuteChangedHandler final : public ctl::implements<wf::IEventHandler<IInspectable*>>
    {
    public:
        explicit XamlUICommandChildCanExecuteChangedHandler(_In_ ctl::WeakRefPtr weakOwner)
            : m_weakOwner(std::move(weakOwner))
        {}

        IFACEMETHODIMP Invoke(_In_opt_ IInspectable* sender, _In_opt_ IInspectable* args) override
        {
            ctl::ComPtr<XamlUICommand> owner = m_weakOwner.AsOrNull<XamlUICommand>();
            if (owner)
            {
                IFC_RETURN(owner->OnChildCanExecuteChanged());
            }
            return S_OK;
        }

    private:
        ctl::WeakRefPtr m_weakOwner;
    };
}

XamlUICommand::~XamlUICommand()
{
    // The handler only holds this command weakly, so leaving it on an unreachable child (or during shutdown) is safe.
    if (auto child = m_tpSubscribedChildCommand.GetSafeReference())
    {
        IGNOREHR(child->remove_CanExecuteChanged(m_childCanExecuteChangedToken));
    }
}

_Check_return_ HRESULT XamlUICommand::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    const bool isCommandChange = args.m_pDP->GetIndex() == KnownPropertyIndex::XamlUICommand_Command;

    // Before the base call: it raises property-changed callbacks and bindings, which can set Command again.
    if (isCommandChange)
    {
        IFC_RETURN(UpdateChildCommandSubscription());
    }

    IFC_RETURN(XamlUICommandGenerated::OnPropertyChanged2(args));

    // CanExecute includes the child command's CanExecute, so replacing the child can change the result.
    if (isCommandChange && GetEventSourceNoRef(KnownEventIndex::XamlUICommand_CanExecuteChanged))
    {
        IFC_RETURN(NotifyCanExecuteChangedImpl());
    }

    return S_OK;
}

// Makes the CanExecuteChanged subscription match the current Command. The child's add/remove accessors can set
// Command again; that nested call only marks the subscription out of date and this call re-reads Command.
_Check_return_ HRESULT XamlUICommand::UpdateChildCommandSubscription()
{
    if (m_isUpdatingChildCommandSubscription)
    {
        m_isChildCommandSubscriptionUpdatePending = true;
        return S_OK;
    }

    m_isUpdatingChildCommandSubscription = true;
    auto resetUpdating = wil::scope_exit([this]()
    {
        m_isUpdatingChildCommandSubscription = false;
    });

    do
    {
        m_isChildCommandSubscriptionUpdatePending = false;

        ctl::ComPtr<ICommand> command;
        IFC_RETURN(get_Command(&command));

        if (ctl::are_equal(command.Get(), m_tpSubscribedChildCommand.Get()))
        {
            continue;
        }

        if (m_tpSubscribedChildCommand)
        {
            ctl::ComPtr<ICommand> oldCommand(m_tpSubscribedChildCommand.Get());
            const EventRegistrationToken oldToken = m_childCanExecuteChangedToken;
            m_tpSubscribedChildCommand.Clear();
            m_childCanExecuteChangedToken = {};

            // SYNC_CALL_TO_APP DIRECT - This next line may directly call out to app code.
            IGNOREHR(oldCommand->remove_CanExecuteChanged(oldToken));
        }

        if (command)
        {
            if (!m_spChildCanExecuteChangedHandler)
            {
                ctl::WeakRefPtr weakThis;
                IFC_RETURN(ctl::AsWeak(this, &weakThis));
                m_spChildCanExecuteChangedHandler.Attach(new XamlUICommandChildCanExecuteChangedHandler(std::move(weakThis)));
            }

            EventRegistrationToken token = {};

            // SYNC_CALL_TO_APP DIRECT - This next line may directly call out to app code.
            // If the child does not accept the handler, stay unsubscribed (as before the relay existed) rather than
            // failing the Command property set.
            if (SUCCEEDED(command->add_CanExecuteChanged(m_spChildCanExecuteChangedHandler.Get(), &token)))
            {
                SetPtrValue(m_tpSubscribedChildCommand, command.Get());
                m_childCanExecuteChangedToken = token;
            }
        }
    } while (m_isChildCommandSubscriptionUpdatePending);

    return S_OK;
}

_Check_return_ HRESULT XamlUICommand::OnChildCanExecuteChanged()
{
    // XamlUICommand.CanExecuteChanged is raised only on the UI thread, like the public NotifyCanExecuteChanged().
    // A child command may raise from another thread; drop that notification instead of failing the child's raise,
    // because this subscription exists even when nothing listens to this XamlUICommand.
    if (FAILED(CheckThread()))
    {
        return S_OK;
    }

    // A notification that arrives while this command is raising is relayed as a nested raise (for example a listener
    // changed the child), like a direct ICommand would be. Only when the Command chain leads back to this command
    // (A.Command = B, B.Command = A, or A.Command = A) is it this command's own notification coming back: drop it,
    // or it would recurse until the stack overflows.
    if (m_isRaisingCanExecuteChanged)
    {
        bool isInCycle = false;
        IFC_RETURN(IsInChildCommandCycle(&isInCycle));
        if (isInCycle)
        {
            return S_OK;
        }
    }

    IFC_RETURN(NotifyCanExecuteChangedImpl());
    return S_OK;
}

// True if following Command from this XamlUICommand through XamlUICommand children reaches a command again.
_Check_return_ HRESULT XamlUICommand::IsInChildCommandCycle(_Out_ bool* isInCycle)
{
    *isInCycle = false;

    std::vector<ctl::ComPtr<IUnknown>> visited;
    ctl::ComPtr<IUnknown> thisAsUnknown;
    IFC_RETURN(ctl::do_query_interface(thisAsUnknown, this));
    visited.push_back(thisAsUnknown);

    ctl::ComPtr<IXamlUICommand> current;
    IFC_RETURN(ctl::do_query_interface(current, this));

    while (current)
    {
        ctl::ComPtr<ICommand> child;
        IFC_RETURN(current->get_Command(&child));

        ctl::ComPtr<IXamlUICommand> childAsUICommand = child.AsOrNull<IXamlUICommand>();
        if (!childAsUICommand)
        {
            return S_OK;
        }

        ctl::ComPtr<IUnknown> childAsUnknown;
        IFC_RETURN(childAsUICommand.As(&childAsUnknown));
        for (const auto& seen : visited)
        {
            if (seen.Get() == childAsUnknown.Get())
            {
                *isInCycle = true;
                return S_OK;
            }
        }

        visited.push_back(childAsUnknown);
        current = childAsUICommand;
    }

    return S_OK;
}

/* static */ _Check_return_ HRESULT XamlUICommand::GetFocusedCommandingContainer(_Outptr_result_maybenull_ CommandingContainer** commandingContainer)
{
    *commandingContainer = nullptr;
    
    ctl::ComPtr<DependencyObject> focusedElement;
    IFC_RETURN(GetFocusedElement(&focusedElement));
    
    ctl::ComPtr<xaml::IDependencyObject> currentObject(focusedElement);
    ctl::ComPtr<ICommandingContainer> container;

    // To get the command target, first we need to find the commanding container.
    // If there is one, the command target is the last focused element of its commanding target.
    // If there isn't one, then we can't determine a command target - we'll return null.
    while (currentObject)
    {
        // We'll first see if this object itself is the commanding container.
        container = currentObject.AsOrNull<ICommandingContainer>();

        // If it's not, we'll see if this is a commanding target associated with a commanding container.
        if (!container)
        {
            IFC_RETURN(CommandingContainerFactory::GetCommandingContainerStatic(currentObject.Get(), &container));
        }

        if (container)
        {
            break;
        }

        ctl::ComPtr<xaml::IDependencyObject> parent;
        IFC_RETURN(VisualTreeHelper::GetParentStatic(currentObject.Get(), &parent));
        currentObject = parent;
    }

    if (container)
    {
        ctl::ComPtr<CommandingContainer> containerImpl;
        IFC_RETURN(container.As(&containerImpl));
        *commandingContainer = containerImpl.Detach();
    }
    
    return S_OK;
}
