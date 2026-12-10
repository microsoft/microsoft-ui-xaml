// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using OM;
using System;
using XamlOM;

namespace Microsoft.UI.Xaml.Data
{
    [AttributeUsage(AttributeTargets.Class)]
    public class BindableAttribute : Attribute
    {
    }

    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    public interface ICollectionViewFactory
    {
        [ReturnTypeParameterName("result")]
        ICollectionView CreateView();
    }

    [HideFromOldCodeGen]
    public interface ISupportIncrementalLoading
    {
        [ReturnTypeParameterName("operation")]
        Windows.Foundation.IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count);

        [OrderHint(0)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        bool HasMoreItems { get; }
    }

    [CodeGen(CodeGenLevel.LookupOnly)]
    [TypeTable(IsExcludedFromDXaml = true, IsExcludedFromCore = true)]
    [HandWritten]
    [Guids(ClassGuid = "e67bf85d-ca76-4f23-a5f4-fdc42492ea3c")]
    public static class BindingOperations
    {
        public static void SetBinding(DependencyObject target, DependencyProperty dp, BindingBase binding)
        {
        }
    }

    [FrameworkTypePattern]
    [TypeTable(IsExcludedFromNewTypeTable = true)]
    [Guids(ClassGuid = "9ce9134c-3878-4a0f-9346-044b7c15e3a8")]
    public class PropertyChangedEventArgs
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        public Windows.Foundation.String PropertyName
        {
            get;
            internal set;
        }

        [FactoryMethodName("CreateInstance")]
        public PropertyChangedEventArgs([Optional] Windows.Foundation.String name) { }
    }

    public interface INotifyPropertyChanged
    {
        event Microsoft.UI.Xaml.Data.PropertyChangedEventHandler PropertyChanged;
    }

    [ClassFlags(CoreTypeIsExternalObjectReference = true, IsMarkupExtension = true)]
    [OldCodeGenBaseType(typeof(Microsoft.UI.Xaml.DependencyObject))]
    [NativeName("CRelativeSource")]
    [Guids(ClassGuid = "b874679c-e5c6-4b65-9793-7529c3b31592")]
    public class RelativeSource
     : MarkupExtensionBase
    {
        [DependencyPropertyModifier(Modifier.Internal)]
        [OffsetFieldName("m_eMode")]
        public Microsoft.UI.Xaml.Data.RelativeSourceMode Mode
        {
            get;
            set;
        }

        public RelativeSource() { }
    }

    public interface IValueConverter
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Object Convert(Windows.Foundation.Object value, Windows.UI.Xaml.Interop.TypeName targetType, [Optional] Windows.Foundation.Object parameter, [Optional] Windows.Foundation.String language);

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Object ConvertBack(Windows.Foundation.Object value, Windows.UI.Xaml.Interop.TypeName targetType, [Optional] Windows.Foundation.Object parameter, [Optional] Windows.Foundation.String language);
    }

    [TypeTable(IsExcludedFromCore = true)]
    [OldCodeGenBaseType(typeof(DependencyObject))]
    [NativeName("CBindingBase")]
    [Guids(ClassGuid = "1654f710-d87e-43c4-a2ce-70be6d813ec8")]
    public class BindingBase
     : Microsoft.UI.Xaml.MarkupExtensionBase
    {
        public BindingBase() { }
    }

    [CodeGen(partial: true)]
    [CoreBaseType(typeof(Microsoft.UI.Xaml.DependencyObject), NewCodeGenBaseType = typeof(BindingBase))]
    [ClassFlags(CoreTypeIsExternalObjectReference = true, IsISupportInitialize = true, IsMarkupExtension = true)]
    [Implements(typeof(Microsoft.UI.Xaml.ComponentModel.ISupportInitialize))]
    [NativeName("CBinding")]
    [Guids(ClassGuid = "9fe108de-6fec-4a38-972d-dd6015ab7621")]
    public class Binding
     : Microsoft.UI.Xaml.Data.BindingBase
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CoreType(typeof(Windows.Foundation.String))]
        [OffsetFieldName("m_strPath")]
        public Microsoft.UI.Xaml.PropertyPath Path
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.BindingMode Mode
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.Object Source
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        [PropertyFlags(IsExcludedFromVisualTree = true)]
        public Microsoft.UI.Xaml.Data.RelativeSource RelativeSource
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String ElementName
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.IValueConverter Converter
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.Object ConverterParameter
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String ConverterLanguage
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.Object FallbackValue
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.Object TargetNullValue
        {
            get;
            set;
        }

        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.UpdateSourceTrigger UpdateSourceTrigger
        {
            get;
            set;
        }

        public Binding() { }
    }

    [CodeGen(partial: true)]
    [TypeFlags(IsCreateableFromXAML = false)]
    [TypeTable(IsExcludedFromDXaml = true, IsExcludedFromCore = true)]
    [Guids(ClassGuid = "dee7b57c-1574-4a67-9941-d17687d0a50d")]
    public abstract class BindingExpressionBase
    {
        internal BindingExpressionBase() { }
    }

    [CodeGen(partial: true)]
    [TypeFlags(IsCreateableFromXAML = false)]
    [TypeTable(IsExcludedFromDXaml = true, IsExcludedFromCore = true)]
    [Guids(ClassGuid = "0cefe851-8761-4e94-b5d3-60f4e7469ad8")]
    public class BindingExpression
     : Microsoft.UI.Xaml.Data.BindingExpressionBase
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [ReadOnly]
        public Windows.Foundation.Object DataItem
        {
            get;
            private set;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [ReadOnly]
        public Microsoft.UI.Xaml.Data.Binding ParentBinding
        {
            get;
            private set;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        public void UpdateSource()
        {
        }

        internal BindingExpression() { }
    }

    [Platform(typeof(PrivateApiContract), 1)]
    [TypeTable(IsExcludedFromCore = true, IsExcludedFromNewTypeTable = true, IsExcludedFromDXaml = true)]
    [EnumFlags(IsExcludedFromNative = true)]
    public enum EffectiveSourceType
    {
        None = 0,
        Binding_Source = 1,
        DataContext = 2,
        Mentor_DataContext = 3,
        Target = 4,
        TemplatedParent = 5,
        Mentor_TemplatedParent = 6,
        ElementName = 7,
        Mentor_ElementName = 8,
    }

    [CodeGen(partial: true)]
    [TypeFlags(IsCreateableFromXAML = false)]
    [FrameworkTypePattern]
    [Guids(ClassGuid = "fd920d83-5697-4be3-b802-b49a78005ed1")]
    public class CurrentChangingEventArgs
     : Microsoft.UI.Xaml.EventArgs
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromDXaml = true)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        public Windows.Foundation.Boolean Cancel
        {
            get;
            set;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromDXaml = true)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [ReadOnly]
        public Windows.Foundation.Boolean IsCancelable
        {
            get;
            private set;
        }

        public CurrentChangingEventArgs() { }

        [FactoryMethodName("CreateWithCancelableParameter")]
        public CurrentChangingEventArgs(Windows.Foundation.Boolean isCancelable) { }
    }

    [FrameworkTypePattern]
    [TypeTable(IsExcludedFromNewTypeTable = true)]
    public struct LoadMoreItemsResult
    {
        public Windows.Foundation.UInt32 Count { get; set; }
    }

    [FrameworkTypePattern]
    public interface ICustomProperty
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.UI.Xaml.Interop.TypeName Type
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.String Name
        {
            get;
        }

        Windows.Foundation.Object GetValue(Windows.Foundation.Object target);
        void SetValue(Windows.Foundation.Object target, Windows.Foundation.Object value);

        Windows.Foundation.Object GetIndexedValue(Windows.Foundation.Object target, Windows.Foundation.Object index);
        void SetIndexedValue(Windows.Foundation.Object target, Windows.Foundation.Object value, Windows.Foundation.Object index);

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Boolean CanWrite
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(2)]
        Windows.Foundation.Boolean CanRead
        {
            get;
        }
    }

    [FrameworkTypePattern]
    public interface ICustomPropertyProvider
    {
        ICustomProperty GetCustomProperty(Windows.Foundation.String name);
        ICustomProperty GetIndexedProperty(Windows.Foundation.String name, Windows.UI.Xaml.Interop.TypeName type);
        Windows.Foundation.String GetStringRepresentation();

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.UI.Xaml.Interop.TypeName Type
        {
            get;
        }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [FrameworkTypePattern]
    [Implements(typeof(Windows.Foundation.Collections.IObservableVector<Windows.Foundation.Object>))]
    public interface ICollectionView
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.Object CurrentItem
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.Int32 CurrentPosition
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.Boolean IsCurrentAfterLast
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.Boolean IsCurrentBeforeFirst
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [CollectionType(CollectionKind.Observable)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Microsoft.UI.Xaml.Controls.ItemCollection CollectionGroups
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [ReadOnly]
        Windows.Foundation.Boolean HasMoreItems
        {
            get;
        }

        [CodeGen(CodeGenLevel.Idl)]
        [EventHandlerType(EventHandlerKind.TypedArgs)]
        event Microsoft.UI.Xaml.EventHandler CurrentChanged;

        [CodeGen(CodeGenLevel.Idl)]
        event Microsoft.UI.Xaml.Data.CurrentChangingEventHandler CurrentChanging;

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentTo([Optional] Windows.Foundation.Object item);

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentToPosition(Windows.Foundation.Int32 index);

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentToFirst();

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentToLast();

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentToNext();

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.Boolean MoveCurrentToPrevious();

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        Windows.Foundation.IAsyncOperation<Microsoft.UI.Xaml.Data.LoadMoreItemsResult> LoadMoreItemsAsync(Windows.Foundation.UInt32 count);
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [FrameworkTypePattern]
    [TypeTable(IsExcludedFromDXaml = false)]
    public interface ICollectionViewGroup
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Windows.Foundation.Object Group
        {
            get;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [CollectionType(CollectionKind.Observable)]
        [ReadOnly]
        [PropertyKind(PropertyKind.PropertyOnly)]
        Microsoft.UI.Xaml.Controls.ItemCollection GroupItems
        {
            get;
        }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICollectionViewGroup), Order = 1)]
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICustomPropertyProvider), Order = 2)]
    [Guids(ClassGuid = "d0133ca0-2b26-41cc-b566-5fae3a65aa65")]
    internal sealed class CollectionViewGroup : DependencyObject
    {
        public CollectionViewGroup() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICollectionView), Order = 1)]
    [Implements(typeof(Microsoft.UI.Xaml.Data.INotifyPropertyChanged), Order = 2)]
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICustomPropertyProvider), Order = 3)]
    [Implements(typeof(Windows.Foundation.Collections.IVector<Windows.Foundation.Object>), Order = 4)]
    [Implements(typeof(Windows.Foundation.Collections.IIterable<Windows.Foundation.Object>), Order = 5)]
    [Guids(ClassGuid = "890bfa69-fe1b-4e08-a931-dcaa672da7b2")]
    internal abstract class CollectionView : DependencyObject
    {
        internal CollectionView() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Guids(ClassGuid = "6aca7ab3-348f-4436-9c0a-0d59a2f96f5a")]
    internal class VectorCollectionView
     : Microsoft.UI.Xaml.Data.CollectionView
    {
        public VectorCollectionView() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Guids(ClassGuid = "c3265e94-53a7-4d16-b89e-32048ee131b8")]
    internal sealed class VectorViewCollectionView
     : Microsoft.UI.Xaml.Data.CollectionView
    {
        public VectorViewCollectionView() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Guids(ClassGuid = "e796d1d4-b265-4db3-80ca-4f42c0484556")]
    internal sealed class IterableCollectionView
     : Microsoft.UI.Xaml.Data.VectorCollectionView
    {
        public IterableCollectionView() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [TypeTable(IsExcludedFromCore = true)]
    [Guids(ClassGuid = "f1c42e4b-1e00-4d22-873c-379d2629a48b")]
    internal sealed class GroupedDataCollectionView
     : Microsoft.UI.Xaml.Data.CollectionView
    {
        public GroupedDataCollectionView() { }
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [NativeName("CCollectionViewSource")]
    [Guids(ClassGuid = "a7dfaf16-d646-4018-99b6-a35729153b5f")]
    [Platform("Feature_ExperimentalApi", typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    public sealed class CollectionViewSource
     : Microsoft.UI.Xaml.DependencyObject
    {
        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.Object Source
        {
            get;
            set;
        }

        [TypeTable(IsExcludedFromCore = true)]
        [ReadOnly]
        public Microsoft.UI.Xaml.Data.ICollectionView View
        {
            get;
            private set;
        }

        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.Boolean IsSourceGrouped
        {
            get;
            set;
        }

        [TypeTable(IsExcludedFromCore = true)]
        public Microsoft.UI.Xaml.PropertyPath ItemsPath
        {
            get;
            set;
        }

        // Opt-in shaping; see docs\design-notes\CollectionViewSourceShaping.md. The descriptor collections are
        // read-only DependencyProperties so markup can fill them (<CollectionViewSource.SortDescriptions>), like
        // ItemsControl.GroupStyle.
        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.SortDescription>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.SortDescription> SortDescriptions
        {
            get;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.GroupDescription>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.GroupDescription> GroupDescriptions
        {
            get;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        public Microsoft.UI.Xaml.Data.CollectionViewComparer CustomSort
        {
            get;
            set;
        }

        // WPF's CollectionViewSource.Culture (a DependencyProperty), as a BCP-47 language tag.
        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.String Culture
        {
            get;
            set;
        }

        // WPF's CollectionViewSource.IsLive*Requested (DependencyProperties) and Live*Properties, applied to View's
        // ICollectionViewLiveShaping.
        [VelocityFeature("Feature_ExperimentalApi")]
        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.Boolean IsLiveSortingRequested
        {
            get;
            set;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.Boolean IsLiveFilteringRequested
        {
            get;
            set;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [TypeTable(IsExcludedFromCore = true)]
        public Windows.Foundation.Boolean IsLiveGroupingRequested
        {
            get;
            set;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveSortingProperties
        {
            get;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveFilteringProperties
        {
            get;
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveGroupingProperties
        {
            get;
        }

        // Builds a tree from the flat source (ICollectionViewHierarchy on View). Like Culture, the CollectionViewSource's
        // own value, applied to each view it creates and to View when it changes.
        [VelocityFeature("Feature_ExperimentalApi")]
        [TypeTable(IsExcludedFromCore = true)]
        public Microsoft.UI.Xaml.Data.HierarchyDescription HierarchyDescription
        {
            get;
            set;
        }

        // WPF's CollectionViewSource.Filter event. As in WPF the delegate form is the view's Filter
        // (ICollectionViewShaping.Filter); the CollectionViewSource has only the event.
        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.Idl)]
        [TypeTable(IsExcludedFromDXaml = true, IsExcludedFromCore = true)]
        public event Microsoft.UI.Xaml.Data.FilterEventHandler Filter;

        public CollectionViewSource() { }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        public void Refresh()
        {
        }

        [VelocityFeature("Feature_ExperimentalApi")]
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        public Windows.Foundation.IClosable DeferRefresh()
        {
            return null;
        }
    }

    // WPF's ListSortDirection, prefixed like CollectionViewStringComparison to avoid ambiguity with
    // System.ComponentModel in C#.
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [DXamlIdlGroup("coretypes2")]
    [TypeTable(IsExcludedFromCore = true)]
    public enum CollectionViewSortDirection
    {
        Ascending = 0,
        Descending = 1,
    }

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(CodeGenLevel.LookupOnly)]
    [ReturnTypeParameterName("accepted")]
    [Platform("Feature_ExperimentalApi", typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    public delegate Windows.Foundation.Boolean CollectionViewFilter(Windows.Foundation.Object item);

    // WPF's ListCollectionView.CustomSort (IComparer) as a delegate: negative, zero or positive as x sorts before, with or after y.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(CodeGenLevel.LookupOnly)]
    [ReturnTypeParameterName("result")]
    [Platform("Feature_ExperimentalApi", typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    public delegate Windows.Foundation.Int32 CollectionViewComparer(Windows.Foundation.Object x, Windows.Foundation.Object y);

    [DXamlIdlGroup("coretypes2")]
    [CodeGen(CodeGenLevel.LookupOnly)]
    [Platform("Feature_ExperimentalApi", typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    public delegate void FilterEventHandler(Windows.Foundation.Object sender, Microsoft.UI.Xaml.Data.FilterEventArgs e);

    [DXamlIdlGroup("coretypes2")]
    [TypeFlags(IsCreateableFromXAML = false)]
    [FrameworkTypePattern]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Guids(ClassGuid = "4c2e9d39-8a3b-4b8e-9f43-5a0c2f7e1d61")]
    public sealed class FilterEventArgs
        : Windows.Foundation.Object
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        public Windows.Foundation.Object Item
        {
            get;
            internal set;
        }

        [PropertyKind(PropertyKind.PropertyOnly)]
        public Windows.Foundation.Boolean Accepted
        {
            get;
            set;
        }

        internal FilterEventArgs() { }
    }

    // WPF's System.StringComparison, for PropertyGroupDescription.StringComparison.
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [DXamlIdlGroup("coretypes2")]
    [TypeTable(IsExcludedFromCore = true)]
    public enum CollectionViewStringComparison
    {
        CurrentCulture = 0,
        CurrentCultureIgnoreCase = 1,
        InvariantCulture = 2,
        InvariantCultureIgnoreCase = 3,
        Ordinal = 4,
        OrdinalIgnoreCase = 5,
    }

    // Shaping capability of an ICollectionView, which it requires. A CollectionViewSource copies its rules into the
    // view's; changes made on the view do not flow back to the CollectionViewSource.
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICollectionView))]
    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    public interface ICollectionViewShaping
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(0)]
        Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.SortDescription> SortDescriptions { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.GroupDescription> GroupDescriptions { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(2)]
        Microsoft.UI.Xaml.Data.CollectionViewFilter Filter { get; set; }

        [OrderHint(3)]
        void Refresh();

        [OrderHint(4)]
        Windows.Foundation.IClosable DeferRefresh();

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(5)]
        Microsoft.UI.Xaml.Data.CollectionViewComparer CustomSort { get; set; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(6)]
        Windows.Foundation.Object SourceCollection { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(7)]
        Windows.Foundation.String Culture { get; set; }

        // WPF's ICollectionView.CanSort / CanFilter / CanGroup: which of the rules above the view applies.
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(8)]
        Windows.Foundation.Boolean CanSort { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(9)]
        Windows.Foundation.Boolean CanFilter { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(10)]
        Windows.Foundation.Boolean CanGroup { get; }
    }

    // WPF's CollectionViewGroup members beyond ICollectionViewGroup: ItemCount and IsBottomLevel. An interface
    // rather than WPF's abstract class, so an app's view can implement it.
    [Implements(typeof(Microsoft.UI.Xaml.Data.ICollectionViewGroup))]
    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    public interface ICollectionViewGroup2
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(0)]
        Windows.Foundation.Int32 ItemCount { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Boolean IsBottomLevel { get; }
    }

    // WPF's ICollectionViewLiveShaping: re-sort, re-filter and re-group an item when one of its properties changes.
    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    public interface ICollectionViewLiveShaping
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(0)]
        Windows.Foundation.Boolean CanChangeLiveSorting { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Boolean CanChangeLiveFiltering { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(2)]
        Windows.Foundation.Boolean CanChangeLiveGrouping { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(3)]
        Windows.Foundation.Boolean? IsLiveSorting { get; set; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(4)]
        Windows.Foundation.Boolean? IsLiveFiltering { get; set; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(5)]
        Windows.Foundation.Boolean? IsLiveGrouping { get; set; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(6)]
        Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveSortingProperties { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(7)]
        Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveFilteringProperties { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(8)]
        Windows.Foundation.Collections.IObservableVector<Windows.Foundation.String> LiveGroupingProperties { get; }
    }

    // WPF's SortDescription. WPF's is a struct; a WinRT struct cannot be created and filled in markup, so this is a
    // DependencyObject (like Setter). As in WPF it is sealed once a SortDescriptions collection holds it: a change then throws.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Guids(ClassGuid = "cb728e57-5e5e-48ee-8eb9-ec1fde42d732")]
    public sealed class SortDescription
        : Microsoft.UI.Xaml.DependencyObject
    {
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String PropertyName
        {
            get;
            set;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.CollectionViewSortDirection Direction
        {
            get;
            set;
        }

        public SortDescription() { }

        [FactoryMethodName("CreateInstanceWithPropertyNameAndDirection")]
        public SortDescription([Optional] Windows.Foundation.String propertyName, Microsoft.UI.Xaml.Data.CollectionViewSortDirection direction) { }
    }

    // WPF's System.ComponentModel.GroupDescription: how a level of groups divides items. Derive from it and override
    // GroupNameFromItemCore (and NamesMatchCore) for custom grouping; PropertyGroupDescription groups by a property.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [FrameworkTypePattern]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Implements(typeof(Microsoft.UI.Xaml.Data.INotifyPropertyChanged))]
    [Guids(ClassGuid = "5a0f4f7e-2a41-4f3e-9b8d-6c1e7d2f9a43")]
    public abstract class GroupDescription
        : Microsoft.UI.Xaml.DependencyObject
    {
        protected GroupDescription() { }

        // WPF's GroupDescription.GroupNames: groups that exist, in this order and before the others, even when empty. A
        // read-only DependencyProperty, so markup can fill it.
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Windows.Foundation.Object>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Windows.Foundation.Object> GroupNames
        {
            get;
        }

        // WPF's GroupDescription.SortDescriptions: orders the groups at this level by their properties (Name, ItemCount).
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        [CollectionType(CollectionKind.Observable, NewCodeGenCollectionType = typeof(Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.SortDescription>))]
        [ReadOnly]
        public Windows.Foundation.Collections.IObservableVector<Microsoft.UI.Xaml.Data.SortDescription> SortDescriptions
        {
            get;
        }

        // WPF's GroupDescription.CustomSort. Compares two of the view's group objects: ICollectionViewGroup (GroupItems),
        // ICollectionViewGroup2 (ItemCount, IsBottomLevel), and the name as the ICustomPropertyProvider property "Name". A
        // top-level group is the object behind CollectionGroups[i].Group. A new group is compared once, while empty (WPF).
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        public Microsoft.UI.Xaml.Data.CollectionViewComparer CustomSort
        {
            get;
            set;
        }

        // WPF's GroupDescription.GroupNameFromItem: the item's group name at this level; culture is the view's Culture
        // (empty when unset). Calls GroupNameFromItemCore, which a derived class overrides.
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        public Windows.Foundation.Object GroupNameFromItem([Optional] Windows.Foundation.Object item, Windows.Foundation.Int32 level, [Optional] Windows.Foundation.String culture)
        {
            return default(Windows.Foundation.Object);
        }

        // WPF's GroupDescription.NamesMatch: whether an item whose group name is itemName belongs to the group groupName.
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        public Windows.Foundation.Boolean NamesMatch([Optional] Windows.Foundation.Object groupName, [Optional] Windows.Foundation.Object itemName)
        {
            return default(Windows.Foundation.Boolean);
        }

        protected virtual Windows.Foundation.Object GroupNameFromItemCore([Optional] Windows.Foundation.Object item, Windows.Foundation.Int32 level, [Optional] Windows.Foundation.String culture)
        {
            return default(Windows.Foundation.Object);
        }

        protected virtual Windows.Foundation.Boolean NamesMatchCore([Optional] Windows.Foundation.Object groupName, [Optional] Windows.Foundation.Object itemName)
        {
            return default(Windows.Foundation.Boolean);
        }

        // WPF's GroupDescription.OnPropertyChanged: raises PropertyChanged; a view that groups by this regroups.
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        protected void OnPropertyChanged([Optional] Microsoft.UI.Xaml.Data.PropertyChangedEventArgs e)
        {
        }
    }

    // WPF's PropertyGroupDescription: groups by a property path, optionally through a Converter.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Guids(ClassGuid = "b161bc24-b3b5-4e1a-93e7-4174c0db7990")]
    public sealed class PropertyGroupDescription
        : Microsoft.UI.Xaml.Data.GroupDescription
    {
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String PropertyName
        {
            get;
            set;
        }

        // WPF's PropertyGroupDescription.Converter: maps the property value to the group name. Convert gets the level as
        // its parameter and the view's Culture as its language, as in WPF.
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.IValueConverter Converter
        {
            get;
            set;
        }

        // WPF's PropertyGroupDescription.StringComparison: how string group names match. Ordinal unless set.
        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Microsoft.UI.Xaml.Data.CollectionViewStringComparison StringComparison
        {
            get;
            set;
        }

        public PropertyGroupDescription() { }

        [FactoryMethodName("CreateInstanceWithPropertyName")]
        public PropertyGroupDescription([Optional] Windows.Foundation.String propertyName) { }

        [FactoryMethodName("CreateInstanceWithConverter")]
        public PropertyGroupDescription([Optional] Windows.Foundation.String propertyName, [Optional] Microsoft.UI.Xaml.Data.IValueConverter converter) { }

        [FactoryMethodName("CreateInstanceWithConverterAndStringComparison")]
        public PropertyGroupDescription([Optional] Windows.Foundation.String propertyName, [Optional] Microsoft.UI.Xaml.Data.IValueConverter converter, Microsoft.UI.Xaml.Data.CollectionViewStringComparison stringComparison) { }
    }

    // How a view builds a tree from a flat source (ICollectionViewHierarchy). Not activatable or derivable yet, so key
    // functions and a children-path form can be added later. Raises PropertyChanged when it changes, as GroupDescription
    // does, so any view that uses it (an app's ICollectionViewHierarchy too) can rebuild.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Implements(typeof(Microsoft.UI.Xaml.Data.INotifyPropertyChanged))]
    [Guids(ClassGuid = "ff0d100e-f6ce-4c27-a75e-17bd1d3dd575")]
    public abstract class HierarchyDescription
        : Microsoft.UI.Xaml.DependencyObject
    {
        internal HierarchyDescription() { }
    }

    // A tree by key and parent key: an item whose ParentKeyPath value equals another item's ItemKeyPath value is that
    // item's child. Both are property paths, as SortDescription.PropertyName.
    [DXamlIdlGroup("coretypes2")]
    [CodeGen(partial: true)]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    [Guids(ClassGuid = "33f6a589-0873-47e5-90cf-c0051f0a8ab2")]
    public sealed class PropertyHierarchyDescription
        : Microsoft.UI.Xaml.Data.HierarchyDescription
    {
        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String ItemKeyPath
        {
            get;
            set;
        }

        [TypeTable(IsExcludedFromCore = true)]
        [DependencyPropertyModifier(Modifier.Internal)]
        public Windows.Foundation.String ParentKeyPath
        {
            get;
            set;
        }

        public PropertyHierarchyDescription() { }

        [FactoryMethodName("CreateInstanceWithKeyPaths")]
        public PropertyHierarchyDescription([Optional] Windows.Foundation.String itemKeyPath, [Optional] Windows.Foundation.String parentKeyPath) { }
    }

    // Optional capability of an ICollectionView (like ICollectionViewLiveShaping): the view shows a tree. Its own list
    // is every node depth-first (parent, then its children); CollectionNodes is the roots. A change is raised by the node
    // lists first, then by the view's own list.
    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    public interface ICollectionViewHierarchy
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(0)]
        Microsoft.UI.Xaml.Data.HierarchyDescription HierarchyDescription { get; set; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Boolean CanBuildHierarchy { get; }

        // The roots (ICollectionViewNode), in sort order; null while the view is flat.
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(2)]
        Windows.Foundation.Collections.IObservableVector<Windows.Foundation.Object> CollectionNodes { get; }

        [OrderHint(3)]
        Microsoft.UI.Xaml.Data.ICollectionViewNode NodeFromItem([Optional] Windows.Foundation.Object item);
    }

    // A node of a hierarchical view: an item the view shows and its children (ICollectionViewNode), in sort order.
    [DXamlIdlGroup("coretypes2")]
    [HideFromOldCodeGen]
    [Platform(typeof(Microsoft.UI.Xaml.WinUIContract), Microsoft.UI.Xaml.WinUIContract.Experimental)]
    [VelocityFeature("Feature_ExperimentalApi")]
    public interface ICollectionViewNode
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(0)]
        Windows.Foundation.Object Item { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(1)]
        Windows.Foundation.Object Key { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(2)]
        Microsoft.UI.Xaml.Data.ICollectionViewNode Parent { get; }

        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(3)]
        Windows.Foundation.Collections.IObservableVector<Windows.Foundation.Object> Children { get; }

        // Kept only as context for the filter: the node does not pass the filter, but a descendant does.
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(4)]
        Windows.Foundation.Boolean IsFilterContext { get; }

        // Whether Children has any node, without making the list. A node raises PropertyChanged("HasChildren") when it
        // changes (INotifyPropertyChanged); a control watches Children instead for a node that does not implement it.
        [PropertyKind(PropertyKind.PropertyOnly)]
        [OrderHint(5)]
        Windows.Foundation.Boolean HasChildren { get; }
    }

    [CodeGen(CodeGenLevel.CoreOnly)]
    [NativeName("CTemplateBindingExtension")]
    [ClassFlags(IsMarkupExtension = true)]
    [Guids(ClassGuid = "d8681455-2bf2-4d1c-9bc1-6763eec37fe4")]
    public sealed class TemplateBinding
     : Microsoft.UI.Xaml.MarkupExtensionBase
    {
        [NativeStorageType(OM.ValueType.valueObject)]
        [OffsetFieldName("m_pSourceProperty")]
        public Microsoft.UI.Xaml.Internal.DependencyPropertyProxy Property
        {
            get;
            set;
        }

        public TemplateBinding() { }
    }

    [TypeTable(IsExcludedFromCore = true)]
    [EnumFlags(IsExcludedFromNative = true)]
    public enum BindingMode
    {
        OneWay = 1,
        OneTime = 2,
        TwoWay = 3,
    }

    [TypeTable(IsExcludedFromCore = true)]
    public enum RelativeSourceMode
    {
        None = 0,
        TemplatedParent = 1,
        Self = 2,
    }

    [TypeTable(IsExcludedFromCore = true)]
    [EnumFlags(IsExcludedFromNative = true)]
    public enum UpdateSourceTrigger
    {
        Default = 0,
        PropertyChanged = 1,
        Explicit = 2,
        LostFocus = 3,
    }

    public delegate void CurrentChangingEventHandler(Windows.Foundation.Object sender, Microsoft.UI.Xaml.Data.CurrentChangingEventArgs e);

    public delegate void PropertyChangedEventHandler(Windows.Foundation.Object sender, Microsoft.UI.Xaml.Data.PropertyChangedEventArgs e);

    [CodeGen(partial: true)]
    [DXamlIdlGroup("coretypes2")]
    [TypeFlags(IsCreateableFromXAML = false)]
    [ClassFlags(IsFreeThreaded = true)]
    [ThreadingModel(ThreadingModel.Both)]
    [FrameworkTypePattern]
    [Guids(ClassGuid = "075d4b8f-4a9d-4d2d-b308-b67b080b4a49")]
    public class ItemIndexRange
        : Windows.Foundation.Object
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        public int FirstIndex
        {
            get;
            private set;
        }

        [PropertyKind(PropertyKind.PropertyOnly)]
        public uint Length
        {
            get;
            private set;
        }

        [CodeGen(CodeGenLevel.IdlAndPartialStub)]
        [PropertyKind(PropertyKind.PropertyOnly)]
        [ReadOnly]
        public int LastIndex
        {
            get;
            private set;
        }

        internal ItemIndexRange() { }

        public ItemIndexRange(int firstIndex, uint length) { }
    }

    [DXamlIdlGroup("Controls2")]
    [TypeTable(IsExcludedFromCore = true)]
    [Implements(typeof(Windows.Foundation.IClosable))]
    [HideFromOldCodeGen]
    public interface IItemsRangeInfo
    {
        void RangesChanged(Microsoft.UI.Xaml.Data.ItemIndexRange visibleRange, Windows.Foundation.Collections.IVectorView<ItemIndexRange> trackedItems);
    }

    [DXamlIdlGroup("Controls2")]
    [TypeTable(IsExcludedFromCore = true)]
    [HideFromOldCodeGen]
    public interface ISelectionInfo
    {
        void SelectRange(ItemIndexRange itemIndexRange);

        void DeselectRange(ItemIndexRange itemIndexRange);

        bool IsSelected(int index);

        Windows.Foundation.Collections.IVectorView<ItemIndexRange> GetSelectedRanges();
    }

    [FrameworkTypePattern]
    [DXamlIdlGroup("coretypes2")]
    [TypeTable(IsExcludedFromNewTypeTable = true)]
    [TypeFlags(IsCreateableFromXAML = false)]
    [Guids(ClassGuid = "be37806e-9c1d-42dc-b217-75d357865832")]
    public sealed class DataErrorsChangedEventArgs : EventArgs
    {
        [PropertyKind(PropertyKind.PropertyOnly)]
        public string PropertyName
        {
            get;
            set;
        }

        [FactoryMethodName("CreateInstance")]
        public DataErrorsChangedEventArgs(Windows.Foundation.String name) { }
    }

    [DXamlIdlGroup("coretypes2")]
    public interface INotifyDataErrorInfo
    {
        bool HasErrors
        {
            get;
        }

        [OrderHint(2)]
        Windows.Foundation.Collections.IIterable<object> GetErrors(Windows.Foundation.String propertyName);

        event Windows.Foundation.EventHandler<DataErrorsChangedEventArgs> ErrorsChanged;
    }
}

