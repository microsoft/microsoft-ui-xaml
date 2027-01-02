// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class CDefinitionBase;
class CLayoutManager;
class GridSharedSizeScope;

class GridSharedSizeState : public std::enable_shared_from_this<GridSharedSizeState>
{
public:
    GridSharedSizeState(
        _In_ const std::shared_ptr<GridSharedSizeScope>& scope,
        _In_ std::wstring groupId);

    void AddMember(_In_ CDefinitionBase* member);
    void RemoveMember(_In_ CDefinitionBase* member);
    void Invalidate();
    void EnsureDeferredValidation(_In_opt_ CLayoutManager* layoutManager);
    void OnLayoutUpdated();

    float GetMinSize();
    const XGRIDLENGTH& GetUserSize();
    uint64_t GetUserSizeVersion();

private:
    void EnsureUserSizeValid();

    std::weak_ptr<GridSharedSizeScope> m_scope;
    std::wstring m_groupId;
    std::vector<CDefinitionBase*> m_registry;
    bool m_broadcastInvalidation = true;
    bool m_userSizeValid = false;
    bool m_deferredValidationRegistered = false;
    uint64_t m_userSizeVersion = 0;
    XGRIDLENGTH m_userSize = { DirectUI::GridUnitType::Auto, {}, 1.0f };
    float m_minSize = 0.0f;
};

class GridSharedSizeScope : public std::enable_shared_from_this<GridSharedSizeScope>
{
public:
    std::shared_ptr<GridSharedSizeState> EnsureSharedState(_In_ const std::wstring& groupId);
    void Remove(_In_ const std::wstring& groupId);

private:
    std::unordered_map<std::wstring, std::shared_ptr<GridSharedSizeState>> m_registry;
};

bool IsValidSharedSizeGroupName(_In_ const xstring_ptr_view& name);
