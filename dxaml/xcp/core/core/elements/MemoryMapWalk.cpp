// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

#ifdef ALLOCATION_TAG_TRACKING

#include "XamlMemoryMap.h"
#include "MetadataAPI.h"
#include "TypeTableStructs.h"
#include "ModifiedValue.h"
#include "docollection.h"
#include "Popup.h"
#include "imagesource.h"
#include "LoadedImageSurface.h"
#include "ImageProvider.h"
#include "ImageCache.h"
#include "DecodedImageCache.h"
#include "ImageDecodeRequest.h"
#include "EncodedImageData.h"
#include "OfferableSoftwareBitmap.h"
#include "RawData.h"
#include "Style.h"
#include "ThemeResource.h"
#include "InheritedProperties.h"
#include "hwrealization.h"
#include "hwtexturemgr.h"
#include "DCompSurface.h"
#include "TextBlock.h"
#include "RichTextBlock.h"
#include "RichTextBlockOverflow.h"
#include "FontAndScriptServices.h"
#include "rtsinterop.h"
#include "textrunproperties.h"
#include "TextDrawingContext.h"
#include "D2DTextDrawingContext.h"
#include "FlowDirection.h"
#include "DirectionalControl.h"
#include "TextRun.h"
#include "TextSource.h"
#include "BlockLayoutEngine.h"
#include "PageNode.h"
#include "ParagraphNode.h"
#include "ParagraphDrawingContext.h"

using namespace DirectUI;

namespace
{
    // Throws when memory runs out, so that the walk can end as failed.
    template <typename T>
    struct MapAllocator
    {
        using value_type = T;

        MapAllocator() = default;
        template <typename U>
        MapAllocator(const MapAllocator<U>&) noexcept {}

        T* allocate(size_t count)
        {
            void* memory = count <= SIZE_MAX / sizeof(T) ? XamlMemoryMap::TryAllocate(count * sizeof(T)) : nullptr;
            if (!memory)
            {
                throw std::bad_alloc();
            }
            return static_cast<T*>(memory);
        }
        void deallocate(T* memory, size_t) noexcept { XamlMemoryMap::Free(memory); }

        template <typename U>
        bool operator==(const MapAllocator<U>&) const noexcept { return true; }
        template <typename U>
        bool operator!=(const MapAllocator<U>&) const noexcept { return false; }
    };

    // A set of addresses. The UI thread waits while the walk frees its memory, and a set with one allocation for each item
    // would take too long for millions of objects. The set is split into tables that grow one at a time, because a table
    // can't stop at the time limit while it grows.
    class AddressSet
    {
    public:
        // True if the address wasn't there yet.
        bool insert(_In_ const void* address)
        {
            const uint64_t hash = Hash(address);
            return m_tables[hash >> (64 - s_tableBits)].Insert(address, hash << s_tableBits);
        }

        void clear()
        {
            for (Table& table : m_tables)
            {
                table.Clear();
            }
        }

    private:
        static constexpr unsigned s_tableBits = 6;

        // The low bits of an address say little, so use the high bits of the product.
        static uint64_t Hash(_In_ const void* address) { return reinterpret_cast<uintptr_t>(address) * 0x9E3779B97F4A7C15ull; }

        class Table
        {
        public:
            bool Insert(_In_ const void* address, uint64_t hash)
            {
                if (m_count * 2 >= m_slots.size())
                {
                    Grow();
                }
                const bool added = Add(address, hash);
                m_count += added;
                return added;
            }

            // Clearing costs time per slot, so one huge collection must not slow every later object down.
            void Clear()
            {
                if (m_slots.size() > 64)
                {
                    *this = Table();
                }
                else if (m_count)
                {
                    std::fill(m_slots.begin(), m_slots.end(), nullptr);
                    m_count = 0;
                }
            }

        private:
            bool Add(_In_ const void* address, uint64_t hash)
            {
                for (size_t i = static_cast<size_t>(hash >> m_shift);; i = (i + 1) & (m_slots.size() - 1))
                {
                    if (m_slots[i] == address)
                    {
                        return false;
                    }
                    if (!m_slots[i])
                    {
                        m_slots[i] = address;
                        return true;
                    }
                }
            }

            void Grow()
            {
                const Slots old = std::move(m_slots);
                m_slots = Slots(old.empty() ? 16 : old.size() * 2);
                m_shift = old.empty() ? 64 - 4 : m_shift - 1;
                for (const void* address : old)
                {
                    if (address)
                    {
                        Add(address, Hash(address) << s_tableBits);
                    }
                }
            }

            using Slots = std::vector<const void*, MapAllocator<const void*>>;
            Slots m_slots; // the size is a power of two; null means free
            size_t m_count = 0;
            unsigned m_shift = 64;
        };

        Table m_tables[1 << s_tableBits];
    };
}

// Sends one UI thread's live objects. It only reads fields that already exist: anything that creates a peer, a
// brush, a visual tree root or a surface on demand would change the memory being measured.
struct MemoryMapWalk
{
    MemoryMapWalk(_In_ CCoreServices* core, XamlMemoryMap::Rundown& rundown)
        : m_core(core)
        , m_rundown(rundown)
    {
    }

    void Run()
    {
        // Popups, island roots and public roots are all children of the main root.
        Walk(m_core->GetMainRootVisual());

        // Image files that no element uses at the moment.
        ImageProvider* provider = m_core->m_imageProvider.get();
        if (provider && provider->m_pStore)
        {
            // Not Traverse(), which can't stop at the time limit.
            for (const auto& entry : provider->m_pStore->m_map)
            {
                if (m_rundown.IsOverLimit())
                {
                    return;
                }
                ImageCache* cache = reinterpret_cast<ImageCache*>(entry.second);
                Image(cache, cache->m_strUri);
            }
        }

        // Resources that no element uses at the moment. They come last so that the time limit cuts them first. Not
        // GetThemeResources() or GetSystemColorsResources(), which load the dictionary.
        Walk(m_core->GetApplicationResourceDictionary());
        Walk(m_core->GetThemeResources_NoLazyLoad());
        Walk(m_core->m_pSystemColorsResources);
    }

private:
    void Walk(_In_opt_ CDependencyObject* root)
    {
        Reach(nullptr, root);
        while (!m_todo.empty() && !m_rundown.IsOverLimit())
        {
            CDependencyObject* object = m_todo.back();
            m_todo.pop_back();
            Visit(object);
        }
    }

    static MemoryMapObjectKind GetKind(_In_ CDependencyObject* object)
    {
        if (object->IsUIElement())
        {
            return MemoryMapObjectElement;
        }
        if (object->OfTypeByIndex<KnownTypeIndex::Brush>())
        {
            return MemoryMapObjectBrush;
        }
        if (object->OfTypeByIndex<KnownTypeIndex::ImageSource>() ||
            object->OfTypeByIndex<KnownTypeIndex::LoadedImageSurface>())
        {
            return MemoryMapObjectImageSource;
        }
        if (IsCollection(object))
        {
            return MemoryMapObjectCollection;
        }
        // Styles, templates and dictionaries, and also transforms, storyboards, text elements and so on.
        return MemoryMapObjectResource;
    }

    static bool IsDictionary(_In_ CDependencyObject* object)
    {
        return object->OfTypeByIndex<KnownTypeIndex::ResourceDictionary>();
    }

    // Not do_pointer_cast<CDOCollection>: its list of types leaves out dictionaries and several collections, and
    // includes PointCollection, which holds points and isn't a CDOCollection.
    static CDOCollection* AsObjectCollection(_In_ CDependencyObject* object)
    {
        const auto collection = do_pointer_cast<CCollection>(object);
        return collection && collection->IsDOCollection() ? static_cast<CDOCollection*>(collection) : nullptr;
    }

    static bool IsCollection(_In_ CDependencyObject* object)
    {
        return AsObjectCollection(object) && !IsDictionary(object);
    }

    static bool IsText(_In_ CDependencyObject* object)
    {
        return object->OfTypeByIndex<KnownTypeIndex::TextElement>();
    }

    // Collections and text elements belong to the object that holds them. Everything else except elements can have
    // several users, so it is never divided between them.
    static bool BelongsToHolder(_In_ CDependencyObject* object)
    {
        return IsCollection(object) || IsText(object);
    }

    // A parent doesn't use its child's memory, so elements are never the target of a link. Neither does a dictionary
    // use what it holds. A brush or image counts as used only by an object that refers to it directly, not by a style,
    // setter or animation that could apply it.
    static bool IsUse(_In_ CDependencyObject* from, _In_ CDependencyObject* to)
    {
        const MemoryMapObjectKind target = GetKind(to);
        if (target == MemoryMapObjectElement || IsDictionary(from))
        {
            return false;
        }
        if (target == MemoryMapObjectBrush || target == MemoryMapObjectImageSource)
        {
            const MemoryMapObjectKind source = GetKind(from);
            return source == MemoryMapObjectElement || source == MemoryMapObjectBrush ||
                source == MemoryMapObjectImageSource || IsText(from);
        }
        return true;
    }

    void Reach(_In_opt_ CDependencyObject* from, _In_opt_ CDependencyObject* to)
    {
        if (!to)
        {
            return;
        }

        // One object can hold another in several properties; send one link for them.
        if (from && IsUse(from, to) && m_linked.insert(to))
        {
            m_rundown.Link(from, to, MemoryMapLinkUses, BelongsToHolder(to) /* owns */);
        }

        if (m_visited.insert(to))
        {
            m_todo.push_back(to);
        }
    }

    // Loops over data of any length check the time limit themselves, because one object can hold most of the memory.
    void Visit(_In_ CDependencyObject* object)
    {
        m_linked.clear();

        const CClassInfo* type = object->GetClassInformation();
        const MemoryMapObjectKind kind = GetKind(object);
        const xstring_ptr typeName = type->GetFullName();
        m_rundown.Object(
            object,
            kind,
            typeName.GetBuffer(),
            typeName.GetCount(),
            nullptr,
            0,
            kind != MemoryMapObjectElement && !BelongsToHolder(object),
            XamlProfilerGetPeerHandle(object));

        Storage(object);
        if (kind == MemoryMapObjectElement)
        {
            ElementStorage(static_cast<CUIElement*>(object));
        }

        if (kind == MemoryMapObjectImageSource)
        {
            if (object->OfTypeByIndex<KnownTypeIndex::LoadedImageSurface>())
            {
                const CLoadedImageSurface* source = static_cast<CLoadedImageSurface*>(object);
                ImageSurface(object, source->m_imageSurfaceWrapper.get());
                Image(object, source->m_imageCache.get());
            }
            else
            {
                const CImageSource* source = static_cast<CImageSource*>(object);
                ImageSurface(object, source->m_pImageSurfaceWrapper);
                if (object->OfTypeByIndex<KnownTypeIndex::VirtualSurfaceImageSource>())
                {
                    Tiles(object, static_cast<CVirtualSurfaceImageSource*>(object)->m_pTiles);
                }
                else if (object->OfTypeByIndex<KnownTypeIndex::RenderTargetBitmap>())
                {
                    Surface(object, static_cast<CRenderTargetBitmap*>(object)->m_rtbTexture.get(), true /* shared */);
                }

                ImageCache* cache = source->m_imageCache.get();
                Image(object, cache);

                // An image that was decoded from an already downloaded file has a second, private cache that holds the
                // decoded pixels. It has no URI of its own. ImageDecodeRequest is the only IAbortableImageOperation.
                const auto request = static_cast<const ImageDecodeRequest*>(source->m_spAbortableImageOperation.get());
                if (request && request->m_imageCache.get() != cache)
                {
                    Image(object, request->m_imageCache.get(), cache ? &cache->m_strUri : &source->m_strSource);
                }
            }
        }

        // The same three places as CDependencyObject::ReferenceTrackerWalkCore.
        const CObjectDependencyProperty* end = MetadataAPI::GetNullObjectProperty();
        for (const CObjectDependencyProperty* property = type->GetFirstObjectProperty(); property != end; property = property->GetNextProperty())
        {
            Reach(object, object->GetDependencyObjectFromPropertyStorage(
                MetadataAPI::GetDependencyPropertyByIndex(property->m_nPropertyIndex)));
        }

        if (object->m_pValueTable)
        {
            for (const auto& entry : *object->m_pValueTable)
            {
                if (m_rundown.IsOverLimit())
                {
                    return;
                }
                if (!CDependencyObject::IsDependencyPropertyBackReference(entry.first))
                {
                    Reach(object, entry.second.value.AsObject());
                }
            }
        }

        if (const ModifiedValuesList* modifiedValues = object->GetModifiedValuesStorage())
        {
            for (const auto& modifiedValue : *modifiedValues)
            {
                if (m_rundown.IsOverLimit())
                {
                    return;
                }
                Reach(object, modifiedValue->m_baseValue.AsObject());
                Reach(object, modifiedValue->m_animatedValue.AsObject());
            }
        }

        if (object->IsUIElement())
        {
            Reach(object, static_cast<CUIElement*>(object)->GetChildren());
        }

        if (CDOCollection* collection = AsObjectCollection(object))
        {
            // Up to two items are stored inside the collection itself.
            const auto& items = collection->GetCollection();
            if (!items.is_inline())
            {
                Block(object, items.data(), items.capacity() * sizeof(CDependencyObject*), MemoryMapBlockCollectionStorage);
            }

            for (CDependencyObject* item : *collection)
            {
                if (m_rundown.IsOverLimit())
                {
                    return;
                }
                Reach(object, item);
            }
        }

        // An open popup need not be in anyone's Children.
        const auto popupRoot = do_pointer_cast<CPopupRoot>(object);
        if (popupRoot && popupRoot->m_pOpenPopups)
        {
            // Not GetOpenPopupList(), which allocates a copy.
            const CXcpList<CPopup>& popups = *popupRoot->m_pOpenPopups;
            for (auto popup = popups.NewestBegin(); popup != popups.NewestEnd() && !m_rundown.IsOverLimit(); ++popup)
            {
                Reach(object, *popup);
            }
        }
    }

    void Block(_In_ const void* owner, _In_opt_ const void* address, size_t size, MemoryMapBlockRole role)
    {
        if (address)
        {
            m_rundown.Block(owner, address, size, role);
        }
    }

    // Storage of a std::vector, or of a map that keeps its items in one.
    void VectorBlock(_In_ const void* owner, _In_opt_ const void* address, size_t size, MemoryMapBlockRole role)
    {
        // The STL aligns a larger array inside its allocation, so its address isn't one the tag table knows.
        constexpr size_t largeArray = 4096;
        if (size < largeArray)
        {
            Block(owner, address, size, role);
        }
    }

    template <typename T>
    void Block(_In_ const void* owner, const std::vector<T>& items, MemoryMapBlockRole role)
    {
        VectorBlock(owner, items.data(), items.capacity() * sizeof(T), role);
    }

    template <typename T>
    void MapBlock(_In_ const void* owner, const T& items, MemoryMapBlockRole role)
    {
        if (!items.empty())
        {
            const auto& first = *items.begin();
            VectorBlock(owner, &first, items.capacity() * sizeof(first), role);
        }
    }

    template <typename T>
    void Block(_In_ const void* owner, const DynamicArray<T>& items, MemoryMapBlockRole role)
    {
        // new[] puts the item count in front of items that have a destructor.
        constexpr size_t header = std::is_trivially_destructible<T>::value ? 0 : sizeof(size_t);
        if (items.m_pElements)
        {
            Block(
                owner,
                reinterpret_cast<const uint8_t*>(items.m_pElements) - header,
                items.m_capacity * sizeof(T) + header,
                role);
        }
    }

    // Data that objects share until one of them changes it. A single holder owns it.
    template <typename T, size_t count>
    void CopyOnWriteStorage(_In_ CDependencyObject* object, _In_opt_ const T* data, const wchar_t (&typeName)[count])
    {
        if (!data)
        {
            return;
        }

        if (static_cast<const CReferenceCount*>(data)->m_cReferences == 1)
        {
            Block(object, data, sizeof(T), MemoryMapBlockPropertyStorage);
            return;
        }

        m_rundown.Link(object, data, MemoryMapLinkUses, false /* owns */);
        if (m_visited.insert(data))
        {
            SendObject(data, MemoryMapObjectResource, typeName, nullptr, 0, true /* shared */);
        }
    }

    // The separate allocations that hold an object's property values.
    void Storage(_In_ CDependencyObject* object)
    {
        if (object->IsBitFieldValidPointer())
        {
            Block(object, object->m_valid.pointer, 0 /* size */, MemoryMapBlockPropertyStorage);
        }

        if (const auto values = object->m_pValueTable.get())
        {
            Block(object, values, sizeof(*values), MemoryMapBlockPropertyStorage);
            MapBlock(object, *values, MemoryMapBlockPropertyStorage);
        }

        Block(object, object->m_ref_count.get_control_block(), 0 /* size */, MemoryMapBlockPropertyStorage);

        const TextFormatting* const* formatting = object->GetTextFormattingMember();
        CopyOnWriteStorage(object, formatting ? *formatting : nullptr, L"TextFormatting");
        CopyOnWriteStorage(object, object->m_pInheritedProperties, L"InheritedProperties");

        if (object->DoesAllowMultipleParents())
        {
            Block(
                object,
                static_cast<const CMultiParentShareableDependencyObject*>(object)->m_rgParentAssociation,
                MemoryMapBlockPropertyStorage);
        }

        if (const ThemeResourceMap* themeResources = object->GetThemeResourcesStorage())
        {
            MapBlock(object, *themeResources, MemoryMapBlockPropertyStorage);
            for (const auto& entry : *themeResources)
            {
                if (m_rundown.IsOverLimit())
                {
                    return;
                }
                const CThemeResource* themeResource = entry.second.get();
                m_rundown.Link(object, themeResource, MemoryMapLinkUses, false /* owns */);
                if (m_visited.insert(themeResource))
                {
                    SendObject(themeResource, MemoryMapObjectResource, L"ThemeResource", nullptr, 0, true /* shared */);
                }
            }
        }
    }

    void ElementStorage(_In_ CUIElement* element)
    {
        if (element->m_eventList)
        {
            Block(element, element->m_eventList.get(), sizeof(*element->m_eventList), MemoryMapBlockPropertyStorage);
            Block(element, *element->m_eventList, MemoryMapBlockPropertyStorage);
        }
        Block(element, element->m_pLayoutTransitionStorage, 0 /* size */, MemoryMapBlockPropertyStorage);

        if (element->m_propertyRenderData.IsRenderWalkTypeForComposition())
        {
            const auto& renderData = element->m_propertyRenderData.pc;
            for (const PCRenderDataList* visuals : { renderData.pPreChildrenRenderData, renderData.pPostChildrenRenderData })
            {
                if (visuals)
                {
                    Block(element, visuals, sizeof(*visuals), MemoryMapBlockPropertyStorage);
                    Block(element, visuals->m_data, visuals->m_actualSize * sizeof(ixp::IVisual*), MemoryMapBlockPropertyStorage);
                }
            }

            // Text realizations are sent with their text layout.
            HWRealization* realization = renderData.pHWRealizationCache;
            if (realization && realization->GetType() == HWRealizationType::Shape)
            {
                HWShapeRealization* shape = static_cast<HWShapeRealization*>(realization);
                Block(element, shape, sizeof(*shape), MemoryMapBlockPropertyStorage);
                Surface(element, shape->GetFillHwTexture());
                Surface(element, shape->GetStrokeHwTexture());
            }
        }

        if (element->OfTypeByIndex<KnownTypeIndex::FrameworkElement>())
        {
            CFrameworkElement* frameworkElement = static_cast<CFrameworkElement*>(element);
            if (frameworkElement->IsBitFieldValidPointer())
            {
                Block(element, frameworkElement->m_setByStyle.pointer, 0 /* size */, MemoryMapBlockPropertyStorage);
            }
            if (frameworkElement->m_pLayoutProperties != &CFrameworkElement::DefaultLayoutProperties)
            {
                Block(
                    element,
                    frameworkElement->m_pLayoutProperties,
                    sizeof(FrameworkElementGroupStorage),
                    MemoryMapBlockPropertyStorage);
            }
            Block(element, frameworkElement->m_pTemplateBindingData.get(), 0 /* size */, MemoryMapBlockPropertyStorage);
            Reach(element, frameworkElement->m_pImplicitStyle.get());
        }

        if (element->OfTypeByIndex<KnownTypeIndex::TextBlock>())
        {
            const CTextBlock* text = static_cast<const CTextBlock*>(element);
            Block(element, text->m_pTextView, 0 /* size */, MemoryMapBlockTextLayout);
            Block(element, text->m_pFontContext, 0 /* size */, MemoryMapBlockTextLayout);
            Block(element, text->m_pBlockLayout, sizeof(BlockLayoutEngine), MemoryMapBlockTextLayout);
            Block(element, text->m_pSelectionManager, 0 /* size */, MemoryMapBlockTextLayout);
            Mask(element, text->m_alphaMask, MemoryMapBlockTextLayout);
            TextLayout(element, text->m_pTextDrawingContext.get());
            TextPage(element, text->m_pPageNode);
        }
        else if (element->OfTypeByIndex<KnownTypeIndex::RichTextBlock>())
        {
            CRichTextBlock* text = static_cast<CRichTextBlock*>(element);
            Block(element, text->GetSingleElementTextView(), 0 /* size */, MemoryMapBlockTextLayout);
            Block(element, text->GetFontContext(), 0 /* size */, MemoryMapBlockTextLayout);
            Block(element, text->GetBlockLayoutEngine(), sizeof(BlockLayoutEngine), MemoryMapBlockTextLayout);
            Block(element, text->GetSelectionManager(), 0 /* size */, MemoryMapBlockTextLayout);
            TextPage(element, text->GetPageNode());
        }
        else if (element->OfTypeByIndex<KnownTypeIndex::RichTextBlockOverflow>())
        {
            CRichTextBlockOverflow* text = static_cast<CRichTextBlockOverflow*>(element);
            Block(element, text->GetSingleElementTextView(), 0 /* size */, MemoryMapBlockTextLayout);
            TextPage(element, text->GetPageNode());
        }
        else if (element->OfTypeByIndex<KnownTypeIndex::Image>())
        {
            Mask(element, static_cast<const CImage*>(element)->m_alphaMask, MemoryMapBlockPropertyStorage);
        }
        else if (element->OfTypeByIndex<KnownTypeIndex::Shape>())
        {
            Mask(element, static_cast<const CShape*>(element)->m_alphaMask, MemoryMapBlockPropertyStorage);
        }
    }

    void Mask(_In_ CUIElement* element, const AlphaMask& mask, MemoryMapBlockRole role)
    {
        Block(element, mask.m_pImpl.get(), 0 /* size */, role);
        if (const DCompSurface* surface = mask.GetBackingSurface())
        {
            Surface(element, surface, false /* shared */);
        }
    }

    // The root of a block layout tree is always a page, and its children are always paragraphs.
    void TextPage(_In_ CUIElement* element, _In_opt_ const BlockNode* page)
    {
        if (!page)
        {
            return;
        }

        Block(element, page, 0 /* size */, MemoryMapBlockTextLayout);
        Block(element, page->GetDrawingContext(), 0 /* size */, MemoryMapBlockTextLayout);
        Block(element, page->GetBreak(), 0 /* size */, MemoryMapBlockTextLayout);

        for (const BlockNode* child = page->GetFirstChild(); child && !m_rundown.IsOverLimit(); child = child->GetNext())
        {
            const ParagraphNode* paragraph = static_cast<const ParagraphNode*>(child);
            Block(element, paragraph, sizeof(*paragraph), MemoryMapBlockTextLayout);
            Block(element, paragraph->m_lines, MemoryMapBlockTextLayout);
            Block(element, paragraph->GetBreak(), 0 /* size */, MemoryMapBlockTextLayout);

            // Not GetTextDrawingContext(), which creates one.
            if (const auto context = static_cast<const ParagraphDrawingContext*>(paragraph->GetDrawingContext()))
            {
                Block(element, context, sizeof(*context), MemoryMapBlockTextLayout);
                TextLayout(element, context->m_pTextDrawingContext);
            }
        }
    }

    // Laid-out text: glyph runs, underlines and the surfaces the text was drawn to.
    void TextLayout(_In_ CUIElement* element, _In_opt_ const D2DTextDrawingContext* layout)
    {
        if (!layout)
        {
            return;
        }

        m_rundown.Link(element, layout, MemoryMapLinkUses, true /* owns */);
        if (!m_visited.insert(layout))
        {
            return;
        }
        SendObject(layout, MemoryMapObjectTextLayout, L"TextLayout", nullptr, 0, false /* shared */);

        Block(layout, layout->m_glyphRuns, MemoryMapBlockTextLayout);
        Block(layout, layout->m_lines, MemoryMapBlockTextLayout);
        Block(layout, layout->m_images, MemoryMapBlockTextLayout);

        // Font faces come from caches that all text shares.
        AddressSet fontFaces;
        for (XUINT32 i = 0; i < layout->m_glyphRuns.GetCount() && !m_rundown.IsOverLimit(); i++)
        {
            const PALText::GlyphRun* run = layout->m_glyphRuns.m_pElements[i].GlyphRun;
            if (run)
            {
                Block(layout, run, sizeof(*run), MemoryMapBlockTextLayout);
                Block(layout, run->GlyphIndices, run->GlyphCount * sizeof(*run->GlyphIndices), MemoryMapBlockTextLayout);
                Block(layout, run->GlyphAdvances, run->GlyphCount * sizeof(*run->GlyphAdvances), MemoryMapBlockTextLayout);
                Block(layout, run->GlyphOffsets, run->GlyphCount * sizeof(*run->GlyphOffsets), MemoryMapBlockTextLayout);
                if (run->FontFace && fontFaces.insert(run->FontFace))
                {
                    m_rundown.Link(layout, run->FontFace, MemoryMapLinkUses, false /* owns */);
                    if (m_visited.insert(run->FontFace))
                    {
                        SendObject(run->FontFace, MemoryMapObjectResource, L"FontFace", nullptr, 0, true /* shared */);
                    }
                }
            }
        }

        for (XUINT32 i = 0; i < layout->m_images.GetCount() && !m_rundown.IsOverLimit(); i++)
        {
            Block(layout, layout->m_images.m_pElements[i].pPixelBuffer, 0 /* size */, MemoryMapBlockTextLayout);
        }

        Block(layout, layout->m_highlights, MemoryMapBlockTextLayout);
        for (const auto& highlight : layout->m_highlights)
        {
            if (m_rundown.IsOverLimit())
            {
                return;
            }
            Block(layout, highlight.get(), sizeof(*highlight), MemoryMapBlockTextLayout);
            Block(layout, highlight->Rectangles, MemoryMapBlockTextLayout);
        }

        TextRealization(layout, layout->m_pBaseRealization);
        if (const auto realizations = layout->m_pGlyphRunRealizations)
        {
            Block(layout, realizations, sizeof(*realizations), MemoryMapBlockTextLayout);
            Block(layout, *realizations, MemoryMapBlockTextLayout);
            for (XUINT32 i = 0; i < realizations->GetCount() && !m_rundown.IsOverLimit(); i++)
            {
                TextRealization(layout, realizations->m_pElements[i].TextRealization);
            }
        }
    }

    void TextRealization(_In_ const D2DTextDrawingContext* layout, _In_opt_ const HWTextRealization* realization)
    {
        if (realization)
        {
            Block(layout, realization, sizeof(*realization), MemoryMapBlockTextLayout);
            Surface(layout, realization->GetTextHwTexture());
        }
    }

    void ImageSurface(_In_ CDependencyObject* source, _In_opt_ const ImageSurfaceWrapper* wrapper)
    {
        // Not GetHardwareSurface(), which hides the surface while an image is decoded into it on another thread. That
        // thread writes only pixels; the pointer changes on this thread.
        Surface(source, wrapper ? wrapper->m_pImageSurfaceHardware : nullptr, true /* shared */);
    }

    // The tiles of a virtual surface are regions of one backing surface.
    void Tiles(_In_ CDependencyObject* source, _In_opt_ CTiledSurface* tiles)
    {
        if (!tiles)
        {
            return;
        }

        for (auto tile = tiles->Begin(); tile != tiles->End() && !m_rundown.IsOverLimit(); ++tile)
        {
            const HWTexture* texture = (*tile).second->spCompositorTexture.get();
            if (texture && m_linked.insert(texture->GetCompositionSurface()))
            {
                Surface(source, texture, true /* shared */);
            }
        }
    }

    // Image surfaces are cached for all images with the same source, so none of them owns one.
    void Surface(_In_ const void* from, _In_opt_ const HWTexture* texture, bool shared = false)
    {
        if (!texture)
        {
            return;
        }

        const DCompSurface* surface = texture->GetCompositionSurface();
        if (!surface)
        {
            Block(from, texture, 0 /* size */, MemoryMapBlockObject);
            return;
        }

        if (Surface(from, surface, shared))
        {
            Block(surface, texture, 0 /* size */, MemoryMapBlockObject);
        }
    }

    // XAML's wrapper of a composition surface, and the surface itself, which the compositor describes. The pixels
    // aren't XAML's memory. True the first time.
    bool Surface(_In_ const void* from, _In_ const DCompSurface* surface, bool shared)
    {
        m_rundown.Link(from, surface, MemoryMapLinkUses, !shared /* owns */);
        if (!m_visited.insert(surface))
        {
            return false;
        }
        SendObject(surface, MemoryMapObjectXamlSurface, L"DCompSurface", nullptr, 0, shared);

        // The compositor names a surface by its COM identity, which this pointer need not be.
        if (IDCompositionSurface* nativeSurface = surface->GetIDCompSurface())
        {
            wrl::ComPtr<IUnknown> identity;
            VERIFYHR(nativeSurface->QueryInterface(IID_PPV_ARGS(&identity)));
            m_rundown.Link(surface, identity.Get(), MemoryMapLinkSurface, true /* owns */);
        }
        return true;
    }

    void Image(_In_ CDependencyObject* source, _In_opt_ ImageCache* cache, _In_opt_ const xstring_ptr* uri = nullptr)
    {
        if (cache)
        {
            m_rundown.Link(source, cache, MemoryMapLinkUses, false /* owns */);
            Image(cache, uri ? *uri : cache->m_strUri);
        }
    }

    void Image(_In_ ImageCache* cache, const xstring_ptr& uri)
    {
        if (!m_visited.insert(cache))
        {
            return;
        }

        const wchar_t* name = nullptr;
        size_t nameLength = 0;
        XamlMemoryMap::GetImageName(uri.GetBuffer(), uri.GetCount(), &name, &nameLength);
        SendObject(cache, MemoryMapObjectImageCache, L"ImageCache", name, nameLength, true /* shared */);

        if (const EncodedImageData* encoded = cache->m_encodedImageData.get())
        {
            m_rundown.Link(cache, encoded, MemoryMapLinkUses, false /* owns */);
            if (m_visited.insert(encoded))
            {
                SendObject(encoded, MemoryMapObjectEncodedImage, L"EncodedImageData", name, nameLength, true /* shared */);

                // Other kinds of raw data belong to the app or the system and may start inside a larger block.
                if (const IRawData* raw = encoded->m_pRawData.get())
                {
                    Block(encoded, raw->GetAllocation(), raw->GetSize(), MemoryMapBlockEncodedImage);
                }
            }
        }

        for (const auto& decoded : cache->m_decodedImages)
        {
            if (m_rundown.IsOverLimit())
            {
                return;
            }
            m_rundown.Link(cache, decoded.get(), MemoryMapLinkUses, true /* owns */);
            if (m_visited.insert(decoded.get()))
            {
                SendObject(decoded.get(), MemoryMapObjectDecodedImage, L"DecodedImageCache", name, nameLength, false /* shared */);

                // Not GetBuffer(), which fails fast while the memory is offered.
                const OfferableSoftwareBitmap* bitmap = decoded->GetSurface();
                const void* pixels = bitmap ? bitmap->m_offerableMemory.GetBuffer() : nullptr;
                if (pixels)
                {
                    m_rundown.Block(decoded.get(), pixels, bitmap->GetBufferSize(), MemoryMapBlockDecodedImage);
                }
            }
        }
    }

    template <size_t count>
    void SendObject(
        _In_ const void* object,
        MemoryMapObjectKind kind,
        const wchar_t (&typeName)[count],
        _In_reads_opt_(nameLength) const wchar_t* name,
        size_t nameLength,
        bool shared)
    {
        m_rundown.Object(object, kind, typeName, count - 1, name, nameLength, shared, 0 /* peerId */);
    }

    CCoreServices* m_core;
    XamlMemoryMap::Rundown& m_rundown;
    AddressSet m_visited;
    AddressSet m_linked; // to, for the object being visited
    std::vector<CDependencyObject*, MapAllocator<CDependencyObject*>> m_todo;
};

namespace
{
    // Doesn't use ExecuteOnUIThread: that queues the executor before the message that runs it, so if the message can't be
    // allocated, the executor takes the message of the app's next callback. Here the message is all there is to queue.
    HRESULT PostMemoryMapWalk(_In_ void* core, uint64_t rundownId)
    {
        static_assert(sizeof(ULONG_PTR) >= sizeof(rundownId), "The rundown ID must fit in wParam.");

        IXcpHostSite* site = static_cast<CCoreServices*>(core)->GetHostSite();
        IXcpDispatcher* dispatcher = site ? site->GetXcpDispatcher() : nullptr;
        return dispatcher ? dispatcher->QueueDeferredInvoke(XamlMemoryMapMessage, rundownId, 0) : E_FAIL;
    }
}

void XamlMemoryMapRunWalk(_In_ CCoreServices* core, uint64_t rundownId) noexcept
{
    XamlMemoryMap::Rundown rundown(core, rundownId);
    if (rundown.ShouldRun())
    {
        try
        {
#if XCP_MONITOR
            // A check block precedes each object in Debug builds, so object addresses don't match the tag table.
            rundown.Fail(E_NOTIMPL);
#else
            MemoryMapWalk(core, rundown).Run();
#endif
        }
        catch (const std::bad_alloc&)
        {
            rundown.Fail(E_OUTOFMEMORY);
        }
    }
}

void XamlMemoryMapRegisterCore(_In_ CCoreServices* core) noexcept
{
    XamlMemoryMap::Register(core, &PostMemoryMapWalk);
}

#endif
