// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <algorithm>
#include <vector>

// The grouped rows TableViewRowFlattener publishes: an observable vector whose references to the rows (the app's items
// and the GroupedEntry headers) are tracker references, so the reference tracker walk reports them and rows that refer
// back to the page holding the table do not keep it alive. One reference tracker per flattener, with one tracker handle
// per row, as MUXC's Vector has. ReplaceAll raises one Reset. UI-thread affine.
class TrackedRowsVector :
    public ReferenceTracker<
        TrackedRowsVector,
        reference_tracker_implements_t<winrt::Windows::Foundation::Collections::IVector<winrt::IInspectable>>::type,
        winrt::Windows::Foundation::Collections::IIterable<winrt::IInspectable>,
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>
{
    using Change = winrt::Windows::Foundation::Collections::CollectionChange;

    class ChangedArgs : public winrt::implements<ChangedArgs, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs>
    {
    public:
        ChangedArgs(winrt::Windows::Foundation::Collections::CollectionChange change, uint32_t index) : m_change(change), m_index(index) {}
        winrt::Windows::Foundation::Collections::CollectionChange CollectionChange() const noexcept { return m_change; }
        uint32_t Index() const noexcept { return m_index; }

    private:
        winrt::Windows::Foundation::Collections::CollectionChange m_change;
        uint32_t m_index;
    };

    // Holds the vector for the enumeration and reads it through IVector, so a change made meanwhile is seen.
    class Iterator : public winrt::implements<Iterator, winrt::Windows::Foundation::Collections::IIterator<winrt::IInspectable>>
    {
    public:
        explicit Iterator(winrt::Windows::Foundation::Collections::IVector<winrt::IInspectable> const& vector) : m_vector(vector) {}

        winrt::IInspectable Current()
        {
            if (!HasCurrent())
            {
                throw winrt::hresult_out_of_bounds();
            }
            return m_vector.GetAt(m_index);
        }
        bool HasCurrent() { return m_index < m_vector.Size(); }
        bool MoveNext()
        {
            if (HasCurrent())
            {
                ++m_index;
            }
            return HasCurrent();
        }
        uint32_t GetMany(winrt::array_view<winrt::IInspectable> items)
        {
            uint32_t count = 0;
            while (count < items.size() && HasCurrent())
            {
                items[count++] = m_vector.GetAt(m_index++);
            }
            return count;
        }

    private:
        winrt::Windows::Foundation::Collections::IVector<winrt::IInspectable> m_vector;
        uint32_t m_index{ 0 };
    };

public:
    // IVector
    uint32_t Size() { return static_cast<uint32_t>(m_rows.size()); }

    winrt::IInspectable GetAt(uint32_t index)
    {
        if (index >= m_rows.size())
        {
            throw winrt::hresult_out_of_bounds();
        }
        return m_rows[index].get();
    }

    bool IndexOf(winrt::IInspectable const& value, uint32_t& index)
    {
        for (uint32_t i = 0; i < m_rows.size(); ++i)
        {
            if (m_rows[i].get() == value)
            {
                index = i;
                return true;
            }
        }
        index = 0;
        return false;
    }

    uint32_t GetMany(uint32_t startIndex, winrt::array_view<winrt::IInspectable> values)
    {
        uint32_t count = 0;
        for (uint32_t i = startIndex; i < m_rows.size() && count < values.size(); ++i)
        {
            values[count++] = m_rows[i].get();
        }
        return count;
    }

    winrt::Windows::Foundation::Collections::IVectorView<winrt::IInspectable> GetView()
    {
        throw winrt::hresult_not_implemented();
    }

    void SetAt(uint32_t index, winrt::IInspectable const& value)
    {
        if (index >= m_rows.size())
        {
            throw winrt::hresult_out_of_bounds();
        }
        m_rows[index].set(value);
        RaiseVectorChanged(Change::ItemChanged, index);
    }

    void InsertAt(uint32_t index, winrt::IInspectable const& value)
    {
        if (index > m_rows.size())
        {
            throw winrt::hresult_out_of_bounds();
        }
        m_rows.insert(m_rows.begin() + index, Track(value));
        RaiseVectorChanged(Change::ItemInserted, index);
    }

    void RemoveAt(uint32_t index)
    {
        if (index >= m_rows.size())
        {
            throw winrt::hresult_out_of_bounds();
        }
        m_rows.erase(m_rows.begin() + index);
        RaiseVectorChanged(Change::ItemRemoved, index);
    }

    void Append(winrt::IInspectable const& value)
    {
        InsertAt(static_cast<uint32_t>(m_rows.size()), value);
    }

    void RemoveAtEnd()
    {
        if (m_rows.empty())
        {
            throw winrt::hresult_out_of_bounds();
        }
        RemoveAt(static_cast<uint32_t>(m_rows.size()) - 1);
    }

    void Clear()
    {
        m_rows.clear();
        RaiseVectorChanged(Change::Reset, 0);
    }

    // Reuses the tracker handles of the rows it had: a rebuild only retargets them, and creates or deletes handles only
    // for the difference in row count.
    void ReplaceAll(winrt::array_view<winrt::IInspectable const> values)
    {
        const size_t count = values.size();
        const size_t reused = (std::min)(count, m_rows.size());
        for (size_t i = 0; i < reused; ++i)
        {
            m_rows[i].set(values[static_cast<uint32_t>(i)]);
        }
        if (m_rows.size() > count)
        {
            m_rows.erase(m_rows.begin() + count, m_rows.end());
        }
        m_rows.reserve(count);
        for (size_t i = reused; i < count; ++i)
        {
            m_rows.push_back(Track(values[static_cast<uint32_t>(i)]));
        }
        RaiseVectorChanged(Change::Reset, 0);
    }

    // IIterable
    winrt::Windows::Foundation::Collections::IIterator<winrt::IInspectable> First()
    {
        return winrt::make<Iterator>(*this);
    }

    // IObservableVector
    winrt::event_token VectorChanged(winrt::Windows::Foundation::Collections::VectorChangedEventHandler<winrt::IInspectable> const& handler)
    {
        return m_vectorChanged.add(handler);
    }

    void VectorChanged(winrt::event_token const& token)
    {
        m_vectorChanged.remove(token);
    }

private:
    tracker_ref<winrt::IInspectable> Track(winrt::IInspectable const& value)
    {
        return tracker_ref<winrt::IInspectable>{ this, value };
    }

    void RaiseVectorChanged(Change change, uint32_t index)
    {
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const sender = *this;
        m_vectorChanged(sender, winrt::make<ChangedArgs>(change, index));
    }

    // Declared before the event source, so that the rows are destroyed after it.
    std::vector<tracker_ref<winrt::IInspectable>> m_rows;
    event_source<winrt::Windows::Foundation::Collections::VectorChangedEventHandler<winrt::IInspectable>> m_vectorChanged{ this };
};
