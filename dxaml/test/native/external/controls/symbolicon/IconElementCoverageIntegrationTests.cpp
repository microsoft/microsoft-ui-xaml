// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "IconElementCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <map>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    const wchar_t c_validImageUri[] = L"ms-appx:///resources/native/controls/iconsourceelement/bitimg.png";
    const wchar_t c_missingImageUri1[] = L"ms-appx:///resources/native/controls/iconsourceelement/DoesNotExist1.png";
    const wchar_t c_missingImageUri2[] = L"ms-appx:///resources/native/controls/iconsourceelement/DoesNotExist2.png";
    const int c_validImageSize = 32;

    bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == second;
        }

        wrl::ComPtr<IUnknown> firstIdentity;
        wrl::ComPtr<IUnknown> secondIdentity;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
        return firstIdentity.Get() == secondIdentity.Get();
    }

    // Returns the single child of the single Grid child of 'parent' (UI thread only).
    template <typename TChild>
    TChild^ GetOnlyGridChild(xaml::DependencyObject^ parent)
    {
        VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(parent));
        auto grid = dynamic_cast<xaml_controls::Grid^>(xaml_media::VisualTreeHelper::GetChild(parent, 0));
        VERIFY_IS_NOT_NULL(grid);
        if (!grid)
        {
            return nullptr;
        }

        VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(grid));
        auto child = dynamic_cast<TChild^>(xaml_media::VisualTreeHelper::GetChild(grid, 0));
        VERIFY_IS_NOT_NULL(child);
        return child;
    }

    bool HasIconDescendant(xaml::DependencyObject^ parent)
    {
        const int count = xaml_media::VisualTreeHelper::GetChildrenCount(parent);
        for (int i = 0; i < count; ++i)
        {
            auto child = xaml_media::VisualTreeHelper::GetChild(parent, i);
            if (dynamic_cast<xaml_controls::IconElement^>(child) != nullptr || HasIconDescendant(child))
            {
                return true;
            }
        }
        return false;
    }

    // Sets a new IconSource, then verifies a TIcon replaced the previously hosted icon.
    template <typename TIcon, typename TMakeSource>
    void SwapIconSourceAndVerify(
        xaml_controls::IconSourceElement^ element,
        xaml_controls::IconElement^& current,
        bool expectNonEmptySize,
        TMakeSource makeSource)
    {
        RunOnUIThread([&]()
        {
            element->IconSource = makeSource();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto previous = current;
            current = nullptr;

            auto icon = dynamic_cast<TIcon^>(GetOnlyGridChild<xaml_controls::IconElement>(element));
            VERIFY_IS_NOT_NULL(icon);
            if (!icon)
            {
                return;
            }

            if (previous != nullptr)
            {
                VERIFY_IS_FALSE(AreSameObject(previous, icon));
                VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(previous));
            }

            if (expectNonEmptySize)
            {
                VERIFY_IS_GREATER_THAN(element->DesiredSize.Width, 0.0f);
                VERIFY_IS_GREATER_THAN(element->DesiredSize.Height, 0.0f);
            }

            current = icon;
        });
    }

    // Bounded poll until the image has a Source (image loads complete asynchronously).
    bool WaitForImageSource(xaml_controls::Image^ image)
    {
        for (int attempt = 0; attempt < 50; ++attempt)
        {
            bool hasSource = false;
            RunOnUIThread([&]()
            {
                hasSource = (image->Source != nullptr);
            });

            if (hasSource)
            {
                return true;
            }

            TestServices::WindowHelper->WaitForIdle();
            ::Sleep(100);
        }
        return false;
    }

    void VerifyImageShowsValidBitmap(xaml_controls::Image^ image)
    {
        VERIFY_IS_TRUE(WaitForImageSource(image));
        RunOnUIThread([&]()
        {
            auto bitmap = dynamic_cast<xaml_imaging::BitmapSource^>(image->Source);
            VERIFY_IS_NOT_NULL(bitmap);
            if (bitmap)
            {
                VERIFY_ARE_EQUAL(c_validImageSize, bitmap->PixelWidth);
                VERIFY_ARE_EQUAL(c_validImageSize, bitmap->PixelHeight);
            }
        });
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SymbolIcon {

    bool IconElementCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool IconElementCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool IconElementCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void IconElementCoverageIntegrationTests::VerifySymbolIconGlyphForEverySymbol()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::SymbolIcon^ symbolIcon = nullptr;

        RunOnUIThread([&]()
        {
            symbolIcon = ref new xaml_controls::SymbolIcon();
            TestServices::WindowHelper->WindowContent = symbolIcon;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textBlock = TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(symbolIcon);
            VERIFY_IS_NOT_NULL(textBlock);
            if (!textBlock)
            {
                return;
            }

            using S = xaml_controls::Symbol;
            // Every member of the public Symbol enum, in declaration order (Previous is the first, XboxOneConsole the last).
            const S symbols[] =
            {
                S::Previous, S::Next, S::Play, S::Pause, S::Edit, S::Save, S::Clear, S::Delete, S::Remove, S::Add, S::Cancel, S::Accept,
                S::More, S::Redo, S::Undo, S::Home, S::Up, S::Forward, S::Back, S::Favorite, S::Camera, S::Setting, S::Video, S::Sync,
                S::Download, S::Mail, S::Find, S::Help, S::Upload, S::Emoji, S::TwoPage, S::LeaveChat, S::MailForward, S::Clock, S::Send,
                S::Crop, S::RotateCamera, S::People, S::OpenPane, S::ClosePane, S::World, S::Flag, S::PreviewLink, S::Globe, S::Trim,
                S::AttachCamera, S::ZoomIn, S::Bookmarks, S::Document, S::ProtectedDocument, S::Page, S::Bullets, S::Comment,
                S::MailFilled, S::ContactInfo, S::HangUp, S::ViewAll, S::MapPin, S::Phone, S::VideoChat, S::Switch, S::Contact,
                S::Rename, S::Pin, S::MusicInfo, S::Go, S::Keyboard, S::DockLeft, S::DockRight, S::DockBottom, S::Remote, S::Refresh,
                S::Rotate, S::Shuffle, S::List, S::Shop, S::SelectAll, S::Orientation, S::Import, S::ImportAll, S::BrowsePhotos,
                S::WebCam, S::Pictures, S::SaveLocal, S::Caption, S::Stop, S::ShowResults, S::Volume, S::Repair, S::Message, S::Page2,
                S::CalendarDay, S::CalendarWeek, S::Calendar, S::Character, S::MailReplyAll, S::Read, S::Link, S::Account, S::ShowBcc,
                S::HideBcc, S::Cut, S::Attach, S::Paste, S::Filter, S::Copy, S::Emoji2, S::Important, S::MailReply, S::SlideShow,
                S::Sort, S::Manage, S::AllApps, S::DisconnectDrive, S::MapDrive, S::NewWindow, S::OpenWith, S::ContactPresence,
                S::Priority, S::GoToToday, S::Font, S::FontColor, S::Contact2, S::Folder, S::Audio, S::Placeholder, S::View,
                S::SetLockScreen, S::SetTile, S::ClosedCaption, S::StopSlideShow, S::Permissions, S::Highlight, S::DisableUpdates,
                S::UnFavorite, S::UnPin, S::OpenLocal, S::Mute, S::Italic, S::Underline, S::Bold, S::MoveToFolder, S::LikeDislike,
                S::Dislike, S::Like, S::AlignRight, S::AlignCenter, S::AlignLeft, S::Zoom, S::ZoomOut, S::OpenFile, S::OtherUser,
                S::Admin, S::Street, S::Map, S::ClearSelection, S::FontDecrease, S::FontIncrease, S::FontSize, S::CellPhone, S::ReShare,
                S::Tag, S::RepeatOne, S::RepeatAll, S::OutlineStar, S::SolidStar, S::Calculator, S::Directions, S::Target, S::Library,
                S::PhoneBook, S::Memo, S::Microphone, S::PostUpdate, S::BackToWindow, S::FullScreen, S::NewFolder, S::CalendarReply,
                S::UnSyncFolder, S::ReportHacked, S::SyncFolder, S::BlockContact, S::SwitchApps, S::AddFriend, S::TouchPointer,
                S::GoToStart, S::ZeroBars, S::OneBar, S::TwoBars, S::ThreeBars, S::FourBars, S::Scan, S::Preview,
                S::GlobalNavigationButton, S::Share, S::Print, S::XboxOneConsole,
            };

            std::map<S, wchar_t> glyphOf;
            std::map<wchar_t, S> symbolOfGlyph;
            unsigned int failures = 0;

            for (const S symbol : symbols)
            {
                const unsigned int value = static_cast<unsigned int>(symbol);
                symbolIcon->Symbol = symbol;
                if (symbolIcon->Symbol != symbol)
                {
                    LOG_OUTPUT(L"Symbol 0x%04X did not round-trip through SymbolIcon.Symbol.", value);
                    ++failures;
                }

                auto text = textBlock->Text;
                if (text == nullptr || text->Length() != 1)
                {
                    LOG_OUTPUT(L"Symbol 0x%04X: expected a single UTF-16 glyph, got %u code units.", value, text ? text->Length() : 0u);
                    ++failures;
                    continue;
                }

                const wchar_t glyph = text->Data()[0];
                if (glyph < 0xE000 || glyph > 0xF8FF)
                {
                    LOG_OUTPUT(L"Symbol 0x%04X: glyph U+%04X is outside the Private Use Area.", value, glyph);
                    ++failures;
                }

                auto existing = symbolOfGlyph.find(glyph);
                if (existing != symbolOfGlyph.end())
                {
                    // Favorite and OutlineStar both depict the outline star (Segoe Fluent Icons FavoriteStar).
                    const bool isOutlineStarPair =
                        (existing->second == S::Favorite && symbol == S::OutlineStar) ||
                        (existing->second == S::OutlineStar && symbol == S::Favorite);
                    if (!isOutlineStarPair)
                    {
                        LOG_OUTPUT(L"Symbols 0x%04X and 0x%04X share glyph U+%04X.", static_cast<unsigned int>(existing->second), value, glyph);
                        ++failures;
                    }
                }
                else
                {
                    symbolOfGlyph[glyph] = symbol;
                }

                glyphOf[symbol] = glyph;
            }

            VERIFY_ARE_EQUAL(0u, failures);
            VERIFY_ARE_EQUAL(ARRAYSIZE(symbols), glyphOf.size());

            // Published Segoe Fluent Icons code points (Learn: "Segoe Fluent Icons font"), for symbols whose names match
            // the published icon names.
            const std::pair<S, wchar_t> published[] =
            {
                { S::Admin, L'\xE7EF' },
                { S::Calculator, L'\xE8EF' },
                { S::Camera, L'\xE722' },
                { S::Directions, L'\xE8F0' },
                { S::Emoji, L'\xE899' },
                { S::Help, L'\xE897' },
                { S::Library, L'\xE8F1' },
                { S::RepeatAll, L'\xE8EE' },
                { S::RepeatOne, L'\xE8ED' },
                { S::Street, L'\xE913' },
                { S::Tag, L'\xE8EC' },
                { S::Previous, L'\xE892' },
                { S::Next, L'\xE893' },
                { S::Add, L'\xE710' },
                { S::Delete, L'\xE74D' },
                { S::Favorite, L'\xE734' },
                { S::OutlineStar, L'\xE734' },
                { S::SolidStar, L'\xE735' },
                { S::GlobalNavigationButton, L'\xE700' },
                { S::Share, L'\xE72D' },
                { S::Print, L'\xE749' },
                { S::XboxOneConsole, L'\xE990' },
            };
            for (const auto& entry : published)
            {
                LOG_OUTPUT(L"Symbol 0x%04X: expected U+%04X, actual U+%04X.",
                    static_cast<unsigned int>(entry.first), entry.second, glyphOf[entry.first]);
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(entry.second), static_cast<unsigned int>(glyphOf[entry.first]));
            }

            // A value outside the enum is rendered as its own code point.
            const S undefinedSymbol = static_cast<S>(0xF000);
            try
            {
                symbolIcon->Symbol = undefinedSymbol;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Setting an undefined Symbol threw 0x%08X.", e->HResult);
                VERIFY_FAIL(L"Setting an undefined Symbol value must not throw.");
                return;
            }
            VERIFY_ARE_EQUAL(undefinedSymbol, symbolIcon->Symbol);
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"\uF000", textBlock->Text) == 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            symbolIcon = nullptr;
        });
    }

    void IconElementCoverageIntegrationTests::VerifyIconSourceElementSwapsAndEmptyMeasure()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::IconSourceElement^ element = nullptr;
        xaml_controls::IconElement^ current = nullptr;

        RunOnUIThread([&]()
        {
            element = ref new xaml_controls::IconSourceElement();
            element->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            element->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(element);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(element->IconSource);
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(element));
            VERIFY_ARE_EQUAL(0.0f, element->DesiredSize.Width);
            VERIFY_ARE_EQUAL(0.0f, element->DesiredSize.Height);
            VERIFY_ARE_EQUAL(0.0, element->ActualWidth);
            VERIFY_ARE_EQUAL(0.0, element->ActualHeight);
        });

        LOG_OUTPUT(L"SymbolIconSource, then a second SymbolIconSource.");
        SwapIconSourceAndVerify<xaml_controls::SymbolIcon>(element, current, true, []()
        {
            auto source = ref new xaml_controls::SymbolIconSource();
            source->Symbol = xaml_controls::Symbol::Accept;
            return source;
        });
        SwapIconSourceAndVerify<xaml_controls::SymbolIcon>(element, current, true, []()
        {
            auto source = ref new xaml_controls::SymbolIconSource();
            source->Symbol = xaml_controls::Symbol::Add;
            return source;
        });
        RunOnUIThread([&]()
        {
            auto symbolIcon = dynamic_cast<xaml_controls::SymbolIcon^>(current);
            VERIFY_IS_NOT_NULL(symbolIcon);
            if (symbolIcon)
            {
                VERIFY_ARE_EQUAL(xaml_controls::Symbol::Add, symbolIcon->Symbol);
            }
        });

        LOG_OUTPUT(L"FontIconSource.");
        SwapIconSourceAndVerify<xaml_controls::FontIcon>(element, current, true, []()
        {
            auto source = ref new xaml_controls::FontIconSource();
            source->Glyph = L"\uE700";
            return source;
        });
        RunOnUIThread([&]()
        {
            auto fontIcon = dynamic_cast<xaml_controls::FontIcon^>(current);
            VERIFY_IS_NOT_NULL(fontIcon);
            if (fontIcon)
            {
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"\uE700", fontIcon->Glyph) == 0);
            }
        });

        LOG_OUTPUT(L"BitmapIconSource and PathIconSource.");
        SwapIconSourceAndVerify<xaml_controls::BitmapIcon>(element, current, false, []()
        {
            return ref new xaml_controls::BitmapIconSource();
        });
        SwapIconSourceAndVerify<xaml_controls::PathIcon>(element, current, false, []()
        {
            return ref new xaml_controls::PathIconSource();
        });

        LOG_OUTPUT(L"Null IconSource.");
        RunOnUIThread([&]()
        {
            element->IconSource = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(element->IconSource);
            VERIFY_IS_NOT_NULL(current);
            if (current)
            {
                VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(current));
            }
            VERIFY_IS_FALSE(HasIconDescendant(element));
            VERIFY_ARE_EQUAL(0.0f, element->DesiredSize.Width);
            VERIFY_ARE_EQUAL(0.0f, element->DesiredSize.Height);

            current = nullptr;
            element = nullptr;
        });
    }

    void IconElementCoverageIntegrationTests::VerifyIconElementsLegacyGridTemplate()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::FontIcon^ fontIcon = nullptr;
        xaml_controls::BitmapIcon^ bitmapIcon = nullptr;
        xaml_controls::Image^ image = nullptr;

        VERIFY_IS_FALSE(xaml_settings::XamlOptionalChanges::IsChangeEnabled(
            xaml_settings::XamlChangeId::IconNoGridOptimization));

        RunOnUIThread([&]()
        {
            fontIcon = ref new xaml_controls::FontIcon();
            // Glyph set before the template exists.
            fontIcon->Glyph = L"\uE700";

            bitmapIcon = ref new xaml_controls::BitmapIcon();
            bitmapIcon->UriSource = ref new wf::Uri(ref new Platform::String(c_validImageUri));

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(fontIcon);
            root->Children->Append(bitmapIcon);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textBlock = GetOnlyGridChild<xaml_controls::TextBlock>(fontIcon);
            if (!textBlock)
            {
                return;
            }
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"\uE700", textBlock->Text) == 0);

            fontIcon->Glyph = L"\uE701";
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"\uE701", textBlock->Text) == 0);

            fontIcon->Glyph = L"";
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"", textBlock->Text) == 0);

            image = GetOnlyGridChild<xaml_controls::Image>(bitmapIcon);
        });

        VERIFY_IS_NOT_NULL(image);
        if (image)
        {
            VerifyImageShowsValidBitmap(image);
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(image, GetOnlyGridChild<xaml_controls::Image>(bitmapIcon)));
            image = nullptr;
            bitmapIcon = nullptr;
            fontIcon = nullptr;
        });
    }

    void IconElementCoverageIntegrationTests::VerifyBitmapIconFailedSourceAndRecovery()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::BitmapIcon^ bitmapIcon = nullptr;
        xaml_controls::Image^ probe = nullptr;
        xaml_controls::Image^ image = nullptr;

        auto failedEvent = std::make_shared<Event>();
        auto failedRegistration = CreateSafeEventRegistration(xaml_imaging::BitmapImage, ImageFailed);

        // Points the icon and a probe Image at the same missing file; the probe's ImageFailed
        // is a bounded sync point for the icon's own failed load.
        auto setFailingSourceAndWait = [&](const wchar_t* uri)
        {
            RunOnUIThread([&]()
            {
                failedEvent->Reset();
                bitmapIcon->UriSource = ref new wf::Uri(ref new Platform::String(uri));
                if (image)
                {
                    VERIFY_IS_NULL(image->Source);
                }

                auto probeBitmap = ref new xaml_imaging::BitmapImage();
                if (failedRegistration.IsAttached())
                {
                    failedRegistration.Detach();
                }
                failedRegistration.Attach(probeBitmap, [failedEvent]() { failedEvent->Set(); });
                probeBitmap->UriSource = ref new wf::Uri(ref new Platform::String(uri));
                probe->Source = probeBitmap;
            });
            failedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(ref new Platform::String(uri), bitmapIcon->UriSource->ToString()) == 0);
                auto inner = TreeHelper::GetVisualChildByType<xaml_controls::Image>(bitmapIcon);
                VERIFY_IS_NOT_NULL(inner);
                if (inner)
                {
                    VERIFY_IS_NULL(inner->Source);
                }
            });
        };

        RunOnUIThread([&]()
        {
            bitmapIcon = ref new xaml_controls::BitmapIcon();
            probe = ref new xaml_controls::Image();
            probe->Width = c_validImageSize;
            probe->Height = c_validImageSize;

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(bitmapIcon);
            root->Children->Append(probe);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Two consecutive failing UriSources.");
        setFailingSourceAndWait(c_missingImageUri1);
        setFailingSourceAndWait(c_missingImageUri2);

        LOG_OUTPUT(L"Failing -> valid UriSource.");
        RunOnUIThread([&]()
        {
            bitmapIcon->UriSource = ref new wf::Uri(ref new Platform::String(c_validImageUri));
            image = TreeHelper::GetVisualChildByType<xaml_controls::Image>(bitmapIcon);
        });
        VERIFY_IS_NOT_NULL(image);
        if (!image)
        {
            return;
        }
        VerifyImageShowsValidBitmap(image);

        LOG_OUTPUT(L"Valid -> failing UriSource releases the previous bitmap.");
        setFailingSourceAndWait(c_missingImageUri1);

        LOG_OUTPUT(L"Failing -> valid UriSource again.");
        RunOnUIThread([&]()
        {
            bitmapIcon->UriSource = ref new wf::Uri(ref new Platform::String(c_validImageUri));
        });
        VerifyImageShowsValidBitmap(image);

        RunOnUIThread([&]()
        {
            if (failedRegistration.IsAttached())
            {
                failedRegistration.Detach();
            }
            image = nullptr;
            probe = nullptr;
            bitmapIcon = nullptr;
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::SymbolIcon
