// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"



#include <ObjectWriterFrameUnitTests.h>
#include <ObjectWriterFrame.h>

#include <XamlNamespace.h>
#include <XamlTypeNamespace.h>
#include <XamlType.h>
#include <XamlQualifiedObject.h>
#include <CDependencyObject.h>
#include "ParserUtilities.h"
#include "ParserUnitTestIncludes.h"
#include <ObjectWriter.h>
#include <ObjectWriterContext.h>
#include <ObjectWriterErrorService.h>
#include <ObjectWriterStack.h>
#include <CStaticLock.h>
#include <XcpAllocation.h>
#include <xcperrorresource.h>

class ObjectWriterFrame;
class XamlNamespace;
class XamlTypeNamespace;
class XamlType;
class CDependencyObject;
struct XamlQualifiedObject;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

        namespace
        {
            class DuplicatePropertyErrorReporter final : public ParserErrorReporter
            {
            public:
                XUINT32 errorCode = 0;

            protected:
                HRESULT ReportError(XUINT32 code, XUINT32, XUINT32, XUINT32, XUINT32, const xstring_ptr&) override
                {
                    errorCode = code;
                    return S_OK;
                }
            };

            std::shared_ptr<XamlProperty> MakeDistinctProperty(size_t index)
            {
                // Frame tracking compares tokens; no schema lookup is needed here.
                return std::make_shared<XamlProperty>(nullptr, XamlPropertyToken(tpkNative, static_cast<KnownPropertyIndex>(index + 1)));
            }
        }

        void ObjectWriterFrameUnitTests::VerifyFindNamespaceByPrefix()
        {
            ObjectWriterFrame frame;
            HRESULT hr;

            DECLARE_CONST_STRING_IN_TEST_CODE(goodPrefix, L"Key");
            DECLARE_CONST_STRING_IN_TEST_CODE(badPrefix, L"Not a key");
            auto inNamespace = std::make_shared<XamlTypeNamespace>();

            auto dummyNamespace = frame.FindNamespaceByPrefix(goodPrefix);
            VERIFY_IS_NULL(dummyNamespace);

            hr = frame.AddNamespacePrefix(goodPrefix, inNamespace);

            VERIFY_ARE_EQUAL(hr, S_OK, L"Adding namespace with known key.");

            std::shared_ptr<XamlNamespace> outNamespace = frame.FindNamespaceByPrefix(goodPrefix);
            VERIFY_ARE_EQUAL(inNamespace, outNamespace);

            std::shared_ptr<XamlNamespace> badNamespace = frame.FindNamespaceByPrefix(badPrefix);
            VERIFY_IS_NULL(badNamespace);
            VERIFY_ARE_NOT_EQUAL(inNamespace, badNamespace);
        }

        void ObjectWriterFrameUnitTests::VerifyDirectives()
        {
            ObjectWriterFrame frame;
            HRESULT hr;

            VERIFY_IS_FALSE(frame.exists_Directives());

            std::shared_ptr<DirectiveProperty> dummyProperty;
            std::shared_ptr<DirectiveProperty> spProperty;
            auto spInstance = std::make_shared<XamlQualifiedObject>();

            hr = DirectiveProperty::Create(
                std::shared_ptr<XamlSchemaContext>(),
                xstring_ptr::EmptyString(),
                std::shared_ptr<XamlType>(),
                std::shared_ptr<XamlNamespace>(),
                std::shared_ptr<XamlTextSyntax>(),
                XamlDirectives(),
                spProperty);

            VERIFY_ARE_EQUAL(hr, S_OK);

            hr = frame.add_Directive(spProperty, spInstance);

            VERIFY_ARE_EQUAL(hr, S_OK);
            VERIFY_IS_TRUE(frame.exists_Directives());
            VERIFY_IS_TRUE(frame.contains_Directive(spProperty));
            VERIFY_IS_FALSE(frame.contains_Directive(dummyProperty));

            std::shared_ptr<XamlQualifiedObject> outInstance;
            hr = frame.tryget_Directive(spProperty, outInstance);

            VERIFY_ARE_EQUAL(hr, S_OK);
            VERIFY_ARE_EQUAL(spInstance, outInstance);

            auto dummyInstance = std::make_shared<XamlQualifiedObject>();
            VERIFY_ARE_NOT_EQUAL(dummyInstance, outInstance);
        }

        void ObjectWriterFrameUnitTests::VerifyType()
        {
            ObjectWriterFrame frame;

            VERIFY_IS_FALSE(frame.exists_Type());

            auto dummyType = frame.get_Type();
            VERIFY_IS_NULL(dummyType);

            auto spType = std::make_shared<XamlType>(
                std::shared_ptr<XamlSchemaContext>(),
                std::shared_ptr<XamlNamespace>(),
                XamlTypeToken(),
                xstring_ptr::EmptyString());
            VERIFY_ARE_NOT_EQUAL(dummyType, spType);

            frame.set_Type(spType);
            VERIFY_IS_TRUE(frame.exists_Type());

            VERIFY_ARE_EQUAL(frame.get_Type(), spType);
        }

        void ObjectWriterFrameUnitTests::VerifyMember()
        {
            ObjectWriterFrame frame;

            auto dummyMember = frame.get_Member();
            VERIFY_IS_NULL(dummyMember);
            VERIFY_IS_FALSE(frame.exists_Member());

            auto spMember = std::make_shared<XamlProperty>();
            VERIFY_ARE_NOT_EQUAL(dummyMember, spMember);

            frame.set_Member(spMember);
            VERIFY_IS_TRUE(frame.exists_Member());
            VERIFY_ARE_EQUAL(frame.get_Member(), spMember);

            frame.clear_Member();
            VERIFY_IS_NULL(frame.get_Member());
            VERIFY_IS_FALSE(frame.exists_Member());

            VERIFY_IS_FALSE(frame.get_IsObjectFromMember());

            frame.set_IsObjectFromMember(true);
            VERIFY_IS_TRUE(frame.get_IsObjectFromMember());
        }

        void ObjectWriterFrameUnitTests::VerifyCollection() 
        {
            ObjectWriterFrame frame;

            auto dummyCollection = frame.get_Collection();
            VERIFY_IS_NULL(dummyCollection);

            auto qoCollection = std::make_shared<XamlQualifiedObject>();
            VERIFY_ARE_NOT_EQUAL(dummyCollection, qoCollection);

            frame.set_Collection(qoCollection);
            VERIFY_ARE_EQUAL(frame.get_Collection(), qoCollection);

            frame.clear_Collection();
            VERIFY_IS_NULL(frame.get_Collection());
        }

        void ObjectWriterFrameUnitTests::VerifyInstance() 
        {
            ObjectWriterFrame frame;

            auto dummyInstance = frame.get_Instance();
            VERIFY_IS_NULL(dummyInstance);
            VERIFY_IS_FALSE(frame.exists_Instance());

            auto qoInstance = std::make_shared<XamlQualifiedObject>();
            VERIFY_ARE_NOT_EQUAL(dummyInstance, qoInstance);

            frame.set_Instance(qoInstance);
            VERIFY_IS_TRUE(frame.exists_Instance());
            VERIFY_ARE_EQUAL(frame.get_Instance(), qoInstance);

            frame.clear_Instance();
            VERIFY_IS_NULL(frame.get_Instance());
            VERIFY_IS_FALSE(frame.exists_Instance());
        }

        void ObjectWriterFrameUnitTests::VerifyValue() 
        {
            ObjectWriterFrame frame;

            auto dummyValue = frame.get_Value();
            VERIFY_IS_NULL(dummyValue);
            VERIFY_IS_FALSE(frame.exists_Value());

            auto qoValue = std::make_shared<XamlQualifiedObject>();
            VERIFY_ARE_NOT_EQUAL(dummyValue, qoValue);

            frame.set_Value(qoValue);
            VERIFY_IS_TRUE(frame.exists_Value());
            VERIFY_ARE_EQUAL(frame.get_Value(), qoValue);
        }

        void ObjectWriterFrameUnitTests::VerifyWeakRef() 
        { 
            ObjectWriterFrame frame;
            VERIFY_IS_FALSE(frame.exists_WeakRefInstance());

            frame.set_Instance(std::make_shared<XamlQualifiedObject>());
            VERIFY_IS_TRUE(frame.exists_Instance());
            
            auto object = make_xref<CDependencyObject>();
            auto weakRef = xref::weakref_ptr<CDependencyObject>(object);
            frame.set_WeakRefInstance(weakRef);

            VERIFY_IS_FALSE(frame.exists_Instance());
            VERIFY_ARE_EQUAL(frame.get_WeakRefInstance(), weakRef);

            frame.clear_WeakRefInstance();
            VERIFY_IS_NULL(frame.get_WeakRefInstance());
        }

        void ObjectWriterFrameUnitTests::VerifyAssignedProperties()
        {
            ObjectWriterFrame frame;

            auto spProperty = std::make_shared<XamlProperty>();
            VERIFY_FAILED(spProperty->SetValue(
                std::make_shared<XamlQualifiedObject>(),
                std::make_shared<XamlQualifiedObject>(),
                TRUE));

            VERIFY_IS_FALSE(frame.get_IsPropertyAssigned(spProperty));

            frame.NotifyPropertyAssigned(spProperty);
            VERIFY_IS_TRUE(frame.get_IsPropertyAssigned(spProperty));

            auto dummyProperty = std::make_shared<XamlProperty>();
            VERIFY_IS_TRUE(frame.get_IsPropertyAssigned(dummyProperty));
        }

        void ObjectWriterFrameUnitTests::VerifyAssignedPropertiesAfterStackRelocation()
        {
            THROW_IF_FAILED(DirectUI::StaticLockGlobalInit());
            const auto cleanup = wil::scope_exit([] { DirectUI::StaticLockGlobalDeinit(); });
            for (const size_t count : { 3u, 32u })
            {
                auto reporter = std::make_shared<DuplicatePropertyErrorReporter>();
                auto schema = Parser::ParserUtilities().GetSchemaContext(reporter);
                std::shared_ptr<ObjectWriterContext> context;
                VERIFY_SUCCEEDED(ObjectWriterContext::Create(schema, nullptr, false, nullptr, context));
                ObjectWriterErrorService errors(context, false);
                const XamlPropertyToken padding(tpkNative, KnownPropertyIndex::Border_Padding);

                ObjectWriterStack stack;
                stack.PushScope();
                auto instance = std::make_shared<XamlQualifiedObject>();
                stack.Bottom().set_Instance(instance);
                for (size_t i = 0; i < count - 1; ++i)
                {
                    stack.Bottom().NotifyPropertyAssigned(MakeDistinctProperty(i));
                }
                stack.Bottom().NotifyPropertyAssigned(std::make_shared<XamlProperty>(schema, padding));

                const auto initialAddress = reinterpret_cast<uintptr_t>(&stack.Bottom());
                while (stack.size() < 64 && reinterpret_cast<uintptr_t>(&stack.Bottom()) == initialAddress)
                {
                    stack.PushScope();
                }
                VERIFY_ARE_NOT_EQUAL(initialAddress, reinterpret_cast<uintptr_t>(&stack.Bottom()));
                stack.Bottom().set_Instance(instance);
                auto copy = stack.CopyStack();
                const auto first = MakeDistinctProperty(0);
                const auto last = std::make_shared<XamlProperty>(schema, padding);
                for (const auto& property : { first, last })
                {
                    VERIFY_IS_TRUE(stack.Bottom().get_IsPropertyAssigned(property));
                    VERIFY_IS_TRUE(copy.Bottom().get_IsPropertyAssigned(property));
                }
                stack.Bottom().set_Instance(std::make_shared<XamlQualifiedObject>());
                for (const auto& property : { first, last })
                {
                    VERIFY_IS_FALSE(stack.Bottom().get_IsPropertyAssigned(property));
                    VERIFY_IS_TRUE(copy.Bottom().get_IsPropertyAssigned(property));
                }
                const XamlLineInfo line(12u, 34u);
                VERIFY_SUCCEEDED(errors.ValidateFrameForPropertySet(stack.Bottom(), last, line));
                stack.Bottom().NotifyPropertyAssigned(last);
                VERIFY_IS_TRUE(stack.Bottom().get_IsPropertyAssigned(last));
                VERIFY_ARE_EQUAL(E_FAIL, errors.ValidateFrameForPropertySet(copy.Bottom(), last, line));
                VERIFY_ARE_EQUAL(static_cast<XUINT32>(AG_E_PARSER2_OW_DUPLICATE_MEMBER), reporter->errorCode);
            }
        }

#if DBG // Native allocation counters are always enabled in checked builds.
        void ObjectWriterFrameUnitTests::VerifyAssignedPropertyGrowthAllocations()
        {
            std::array<std::shared_ptr<XamlProperty>, 32> properties;
            const auto beforeSetup = XcpAllocation::GetAllocationCount();
            for (size_t i = 0; i < properties.size(); ++i)
            {
                properties[i] = MakeDistinctProperty(i);
            }
            const auto before = XcpAllocation::GetAllocationCount();
            ObjectWriterFrame frame;
            for (size_t i = 0; i < 3; ++i)
            {
                frame.NotifyPropertyAssigned(properties[i]);
            }
            const auto atThree = XcpAllocation::GetAllocationCount();
            frame.NotifyPropertyAssigned(properties[3]);
            const auto atFour = XcpAllocation::GetAllocationCount();
            for (size_t i = 4; i < 8; ++i)
            {
                frame.NotifyPropertyAssigned(properties[i]);
            }
            const auto atEight = XcpAllocation::GetAllocationCount();
            frame.NotifyPropertyAssigned(properties[8]);
            const auto atNine = XcpAllocation::GetAllocationCount();
            for (size_t i = 9; i < properties.size(); ++i)
            {
                frame.NotifyPropertyAssigned(properties[i]);
            }
            const auto after = XcpAllocation::GetAllocationCount();
            VERIFY_IS_TRUE(before > beforeSetup);
            VERIFY_ARE_EQUAL(before, atThree);
            VERIFY_ARE_EQUAL(atThree + 1, atFour);
            VERIFY_ARE_EQUAL(atFour, atEight);
            VERIFY_ARE_EQUAL(atEight + 1, atNine);
            VERIFY_IS_TRUE(after - before <= 5);
        }

        void ObjectWriterFrameUnitTests::VerifyCopiedFrameReusesAssignedPropertyStorage()
        {
            std::array<std::shared_ptr<XamlProperty>, 4> properties;
            ObjectWriterFrame original;
            original.set_Instance(std::make_shared<XamlQualifiedObject>());
            for (size_t i = 0; i < properties.size(); ++i)
            {
                properties[i] = MakeDistinctProperty(i);
                original.NotifyPropertyAssigned(properties[i]);
            }

            ObjectWriterFrame copy(original);
            copy.set_Instance(std::make_shared<XamlQualifiedObject>());
            const auto equivalentLast = MakeDistinctProperty(properties.size() - 1);
            VERIFY_IS_FALSE(copy.get_IsPropertyAssigned(equivalentLast));
            VERIFY_IS_TRUE(original.get_IsPropertyAssigned(equivalentLast));

            for (size_t i = 0; i < properties.size() - 1; ++i)
            {
                copy.NotifyPropertyAssigned(properties[i]);
            }
            const auto beforeFourth = XcpAllocation::GetAllocationCount();
            copy.NotifyPropertyAssigned(properties.back());
            const auto afterFourth = XcpAllocation::GetAllocationCount();
            VERIFY_ARE_EQUAL(beforeFourth, afterFourth);
            VERIFY_IS_TRUE(copy.get_IsPropertyAssigned(equivalentLast));
        }
#endif

        void ObjectWriterFrameUnitTests::VerifyAssignedPropertiesAcrossCapacity()
        {
            THROW_IF_FAILED(DirectUI::StaticLockGlobalInit());
            const auto cleanup = wil::scope_exit([] { DirectUI::StaticLockGlobalDeinit(); });
            const wchar_t* const attributes[] = {
                L" Width='20'", L" Height='20'", L" MinWidth='1'", L" MinHeight='1'",
                L" MaxWidth='100'", L" MaxHeight='100'", L" Margin='1'", L" CornerRadius='1'",
                L" BorderThickness='1'", L" Background='Red'", L" BorderBrush='Black'", L" HorizontalAlignment='Left'",
                L" VerticalAlignment='Top'", L" Opacity='1'", L" Visibility='Visible'", L" IsHitTestVisible='True'",
                L" AllowDrop='False'", L" UseLayoutRounding='True'", L" FlowDirection='LeftToRight'",
                L" RequestedTheme='Default'", L" Grid.Row='1'", L" Grid.Column='1'", L" Canvas.ZIndex='1'"
            };
            for (const size_t count : std::array<size_t, 5>{ 3, 4, 8, 9, std::size(attributes) + 1 })
            {
                std::wstring markup = L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'";
                for (size_t i = 0; i < count - 1; ++i)
                {
                    markup += attributes[i];
                }
                markup += L" Padding='1'/>";

                auto reporter = std::make_shared<DuplicatePropertyErrorReporter>();
                auto schema = Parser::ParserUtilities().GetSchemaContext(reporter);
                std::shared_ptr<XamlTextReader> reader;
                VERIFY_SUCCEEDED(XamlTextReader::Create(schema, XamlTextReaderSettings(false, true, false),
                    static_cast<XUINT32>(markup.size() * sizeof(wchar_t)), reinterpret_cast<const XUINT8*>(markup.data()), reader));

                ObjectWriterSettings settings;
                settings.set_EnableEncoding(true);
                settings.set_CheckDuplicateProperty(true);
                std::shared_ptr<ObjectWriter> unique, duplicate;
                VERIFY_SUCCEEDED(ObjectWriter::Create(schema, settings, unique));
                VERIFY_SUCCEEDED(ObjectWriter::Create(schema, settings, duplicate));
                HRESULT hr;
                while ((hr = reader->Read()) == S_OK)
                {
                    const auto& node = reader->CurrentNode();
                    VERIFY_SUCCEEDED(unique->WriteNode(node));
                    if (node.get_NodeType() == xntEndObject)
                    {
                        // Repeat the last member on the second writer before closing the element.
                        std::shared_ptr<XamlProperty> padding;
                        VERIFY_SUCCEEDED(schema->GetXamlProperty(XamlPropertyToken(tpkNative, KnownPropertyIndex::Border_Padding), padding));
                        VERIFY_ARE_EQUAL(E_FAIL, duplicate->WriteMember(padding));
                    }
                    else
                    {
                        VERIFY_SUCCEEDED(duplicate->WriteNode(node));
                    }
                }
                VERIFY_SUCCEEDED(hr);
                VERIFY_ARE_EQUAL(static_cast<XUINT32>(AG_E_PARSER2_OW_DUPLICATE_MEMBER), reporter->errorCode);
            }
        }

        void ObjectWriterFrameUnitTests::VerifyReplacementPropertyValues()
        {
            HRESULT hr;

            ObjectWriterFrame frame;
            VERIFY_IS_FALSE(frame.exists_ReplacementPropertyValues());

            auto replacementPropertyValues = std::make_shared<MapPropertyToQO>();
            auto spProperty = std::make_shared<XamlProperty>();
            auto spValue = std::make_shared<XamlQualifiedObject>();
            replacementPropertyValues->push_back(MapPropertyToQO::TPair(spProperty, spValue));

            frame.set_ReplacementPropertyValues(replacementPropertyValues);

            VERIFY_IS_TRUE(frame.exists_ReplacementPropertyValues());

            auto outReplacementPropertyValues = frame.get_ReplacementPropertyValues();
            VERIFY_ARE_EQUAL(replacementPropertyValues, outReplacementPropertyValues);

            std::shared_ptr<XamlQualifiedObject> outValue;
            hr = frame.GetAndRemoveReplacementPropertyValue(spProperty, outValue);
            VERIFY_ARE_EQUAL(hr, S_OK);
            VERIFY_ARE_EQUAL(spValue, outValue);
            VERIFY_IS_FALSE(frame.exists_ReplacementPropertyValues());
            VERIFY_IS_NULL(frame.get_ReplacementPropertyValues());
        }
        
        void ObjectWriterFrameUnitTests::VerifyCompressedStack() 
        {
            ObjectWriterFrame frame;

            VERIFY_IS_FALSE(frame.exists_CompressedStack());

            frame.ensure_CompressedStack();
            VERIFY_IS_TRUE(frame.exists_CompressedStack());

            VERIFY_IS_NOT_NULL(frame.get_CompressedStack());
        }
    }
} } } }
