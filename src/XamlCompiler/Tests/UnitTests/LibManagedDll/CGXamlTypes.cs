// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Data;

namespace LibManagedDll
{
    public class TemplateDictionary : ResourceDictionary
    {
    }

    // An app element whose constructor or own XAML could fill Resources
    public class CustomResourcesPanel : Microsoft.UI.Xaml.Controls.StackPanel
    {
    }

    // Hides FrameworkElement.Resources, which the runtime still uses for lookups
    public class HiddenResourcesPanel : Microsoft.UI.Xaml.Controls.StackPanel
    {
        public new ResourceDictionary Resources { get; set; }
    }

    // Has a Resources property that isn't FrameworkElement.Resources
    public class CustomResourcesObject : DependencyObject
    {
        public ResourceDictionary Resources { get; set; }
    }

    public class LoadableTemplateControl : Microsoft.UI.Xaml.Controls.Control, System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        public bool IsVisible { get; private set; }
        public string Greeting => "Hello world";

        public void SetVisible(bool value)
        {
            IsVisible = value;
            PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(IsVisible)));
        }
    }

    public class MyDataClass
    {
        public String MyProperty { get; set; }
    }

    public class MyStringListClass : List<String>
    {
        public int MyListCount { get; set; }
    }

    public class MyDictionaryClass : Dictionary<String, int>
    {
        public int MyDictionaryCount { get; set; }
    }

    public class MySetterClass
    {
        public int MyPrivateSet { get; private set; }
        public int MyPrivateGet { private get; set; }
    }

    public enum MyEnum
    {
        MyEnum1,
        MyEnum2,
        MyEnum7
    }

    [BindableAttribute]
    [Windows.Foundation.Metadata.CreateFromString(MethodName = "test")]
    public class MyEnumTestClass
    {
        public MyEnum MyEnumValue { get; set; }
    }

    public class MyFieldClass
    {
        public String MyProperty { get; set; }
    }

    [Obsolete]
    [Windows.Foundation.Metadata.CreateFromString(MethodName = "LibManagedDll.ObsoleteClass.FromString")]
    public class ObsoleteClass : FrameworkElement
    {
        [Obsolete]
        public string ObsoleteProperty { get; set; }

        public static ObsoleteClass FromString(string value) => new ObsoleteClass();

        public String MyStringField;
    }

    public class ObsoleteClassHolder : FrameworkElement
    {
        [Obsolete]
        public ObsoleteClass ObsoleteProperty { get; set; }
    }

    public class MyEventClass
    {
        public event EventHandler MyEvent;

        internal void makethecompilerhappy()
        {
            if (MyEvent != null)
            {
                MyEvent(this, null);
            }
        }
    }

    public class MyObservableClass
    {
        public int MyDependencyProperty
        {
            get
            {
                return 1; //  (int)GetValue(MyDependencyPropertyProperty);
            }
            set
            { // SetValue(MyDependencyPropertyProperty, value); 
            }
        }

        // Using a DependencyProperty as the backing store for MyDependencyProperty.  This enables animation, styling, binding, etc...
        public static readonly DependencyProperty MyDependencyPropertyProperty =
            DependencyProperty.Register("MyDependencyProperty", typeof(int), typeof(MyObservableClass), new PropertyMetadata(0));
    }


    public class MyRefReturnClass
    {
        private int _backingField = 0;

        // A ref-return property. Its reflected PropertyType is "System.Int32&"
        // (IsByRef == true), which must not leak into the generated XamlTypeInfo
        // type table as typeof(global::System.Int32&) - that is invalid C#/VB.
        public ref int RefReturnProperty { get { return ref _backingField; } }

        // A normal property that must still be collected as usual.
        public int NormalProperty { get; set; }
    }

    public class MyContentClass
    {
        public object Content { get; set; }
    }

    public class MyBindableClass
    {
        public object Content { get; set; }
    }

    public static class CustomAttachedRow
    {
        public static readonly DependencyProperty RowProperty =
            DependencyProperty.RegisterAttached("Row", typeof(int), typeof(CustomAttachedRow), new PropertyMetadata(0));

        public static int GetRow(DependencyObject obj) => (int)obj.GetValue(RowProperty);
        public static void SetRow(DependencyObject obj, int value) => obj.SetValue(RowProperty, value);
    }

    public class TwoWayEnumBindingPage : Microsoft.UI.Xaml.Controls.Page, System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        private string _inpcText;
        public string InpcText
        {
            get => _inpcText;
            set
            {
                _inpcText = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(InpcText)));
            }
        }

        private MyEnum _inpcEnum;
        public MyEnum InpcEnum
        {
            get => _inpcEnum;
            set
            {
                _inpcEnum = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(InpcEnum)));
            }
        }

        public string SecondaryCode { get; set; }

        public static readonly DependencyProperty SelectedEnumProperty =
            DependencyProperty.Register(nameof(SelectedEnum), typeof(MyEnum), typeof(TwoWayEnumBindingPage), new PropertyMetadata(MyEnum.MyEnum1));

        public MyEnum SelectedEnum
        {
            get => (MyEnum)GetValue(SelectedEnumProperty);
            set => SetValue(SelectedEnumProperty, value);
        }

        public static readonly DependencyProperty PeerEnumProperty =
            DependencyProperty.Register(nameof(PeerEnum), typeof(MyEnum), typeof(TwoWayEnumBindingPage), new PropertyMetadata(MyEnum.MyEnum1));

        public MyEnum PeerEnum
        {
            get => (MyEnum)GetValue(PeerEnumProperty);
            set => SetValue(PeerEnumProperty, value);
        }

        public static readonly DependencyProperty RowIndexProperty =
            DependencyProperty.Register(nameof(RowIndex), typeof(int), typeof(TwoWayEnumBindingPage), new PropertyMetadata(0));

        public int RowIndex
        {
            get => (int)GetValue(RowIndexProperty);
            set => SetValue(RowIndexProperty, value);
        }

        public static readonly DependencyProperty SecondaryRowIndexProperty =
            DependencyProperty.Register(nameof(SecondaryRowIndex), typeof(int), typeof(TwoWayEnumBindingPage), new PropertyMetadata(0));

        public int SecondaryRowIndex
        {
            get => (int)GetValue(SecondaryRowIndexProperty);
            set => SetValue(SecondaryRowIndexProperty, value);
        }

        public static readonly DependencyProperty CodeProperty =
            DependencyProperty.Register(nameof(Code), typeof(string), typeof(TwoWayEnumBindingPage), new PropertyMetadata(string.Empty));

        public string Code
        {
            get => (string)GetValue(CodeProperty);
            set => SetValue(CodeProperty, value);
        }

        public static readonly DependencyProperty AmountProperty =
            DependencyProperty.Register(nameof(Amount), typeof(int), typeof(TwoWayEnumBindingPage), new PropertyMetadata(0));

        public int Amount
        {
            get => (int)GetValue(AmountProperty);
            set => SetValue(AmountProperty, value);
        }

        public static readonly DependencyProperty SliderValueProperty =
            DependencyProperty.Register(nameof(SliderValue), typeof(double), typeof(TwoWayEnumBindingPage), new PropertyMetadata(50.0));

        public double SliderValue
        {
            get => (double)GetValue(SliderValueProperty);
            set => SetValue(SliderValueProperty, value);
        }

        public static readonly DependencyProperty TintColorProperty =
            DependencyProperty.Register(nameof(TintColor), typeof(Windows.UI.Color), typeof(TwoWayEnumBindingPage), new PropertyMetadata(default(Windows.UI.Color)));

        public Windows.UI.Color TintColor
        {
            get => (Windows.UI.Color)GetValue(TintColorProperty);
            set => SetValue(TintColorProperty, value);
        }

        public static readonly DependencyProperty CustomStructProperty =
            DependencyProperty.Register(nameof(CustomStruct), typeof(MyCustomValueStruct), typeof(TwoWayEnumBindingPage), new PropertyMetadata(default(MyCustomValueStruct)));

        public MyCustomValueStruct CustomStruct
        {
            get => (MyCustomValueStruct)GetValue(CustomStructProperty);
            set => SetValue(CustomStructProperty, value);
        }

        public static readonly DependencyProperty SelectedItemObjectProperty =
            DependencyProperty.Register(nameof(SelectedItemObject), typeof(object), typeof(TwoWayEnumBindingPage), new PropertyMetadata(null));

        public object SelectedItemObject
        {
            get => GetValue(SelectedItemObjectProperty);
            set => SetValue(SelectedItemObjectProperty, value);
        }

        public static readonly DependencyProperty NullableIntProperty =
            DependencyProperty.Register(nameof(NullableInt), typeof(int?), typeof(TwoWayEnumBindingPage), new PropertyMetadata(null));

        public int? NullableInt
        {
            get => (int?)GetValue(NullableIntProperty);
            set => SetValue(NullableIntProperty, value);
        }

        public static readonly DependencyProperty NullableCustomStructProperty =
            DependencyProperty.Register(nameof(NullableCustomStruct), typeof(MyCustomValueStruct?), typeof(TwoWayEnumBindingPage), new PropertyMetadata(null));

        public MyCustomValueStruct? NullableCustomStruct
        {
            get => (MyCustomValueStruct?)GetValue(NullableCustomStructProperty);
            set => SetValue(NullableCustomStructProperty, value);
        }

        public static readonly DependencyProperty TranslationVectorProperty =
            DependencyProperty.Register(nameof(TranslationVector), typeof(System.Numerics.Vector3), typeof(TwoWayEnumBindingPage), new PropertyMetadata(default(System.Numerics.Vector3)));

        public System.Numerics.Vector3 TranslationVector
        {
            get => (System.Numerics.Vector3)GetValue(TranslationVectorProperty);
            set => SetValue(TranslationVectorProperty, value);
        }

        public static readonly DependencyProperty ModelProperty =
            DependencyProperty.Register(nameof(Model), typeof(TwoWayModel), typeof(TwoWayEnumBindingPage), new PropertyMetadata(null));

        public TwoWayModel Model
        {
            get => (TwoWayModel)GetValue(ModelProperty);
            set => SetValue(ModelProperty, value);
        }

        public string SameText(string text) => text;

        public string FormatAmount(int amount) => $"${amount}.00";

        public void ParseAmount(string text)
        {
            if (int.TryParse(text, out int parsed))
            {
                Amount = parsed;
            }
        }
    }

    public class TwoWayModel : System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        private string _name;
        public string Name
        {
            get => _name;
            set
            {
                _name = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(Name)));
            }
        }

        public string Title { get; set; }

        private TwoWayModel _detail;
        public TwoWayModel Detail
        {
            get => _detail;
            set
            {
                _detail = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(Detail)));
            }
        }
    }

    public struct MyCustomValueStruct
    {
        public double Value;
        public int Kind;
        public string Label;
    }

    public class CustomStructHost : FrameworkElement
    {
        public static readonly DependencyProperty CustomStructProperty =
            DependencyProperty.Register(nameof(CustomStruct), typeof(MyCustomValueStruct), typeof(CustomStructHost), new PropertyMetadata(default(MyCustomValueStruct)));

        public MyCustomValueStruct CustomStruct
        {
            get => (MyCustomValueStruct)GetValue(CustomStructProperty);
            set => SetValue(CustomStructProperty, value);
        }

        public static readonly DependencyProperty TranslationVectorProperty =
            DependencyProperty.Register(nameof(TranslationVector), typeof(System.Numerics.Vector3), typeof(CustomStructHost), new PropertyMetadata(default(System.Numerics.Vector3)));

        public System.Numerics.Vector3 TranslationVector
        {
            get => (System.Numerics.Vector3)GetValue(TranslationVectorProperty);
            set => SetValue(TranslationVectorProperty, value);
        }
    }

}
