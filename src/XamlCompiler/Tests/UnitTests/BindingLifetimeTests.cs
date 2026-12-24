// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Text.RegularExpressions;
using Microsoft.VisualStudio.TestTools.UnitTesting;

namespace UnitTests
{
    /// <summary>
    /// Tests that a source which outlives a page doesn't keep the page, or its other binding sources, alive.
    /// The sources of a binding hold its tracking object through their events, so that object must not reach them strongly.
    /// The behavior can only be seen by running the generated bindings, so most of these tests compile them against the
    /// stubs of <see cref="TwoWayBindingReentrancyTests"/>.
    /// </summary>
    [TestClass]
    public class BindingLifetimeTests
    {
        private const string LifetimeHelpers = @"
namespace LibManagedDll
{
    public partial class TwoWayEnumBindingPage
    {
        private TextBox SourceBox;
        public void UpdateBindings() => Bindings.Update();
        public void StopTracking() => Bindings.StopTracking();
        public void OnLostFocus(object sender, RoutedEventArgs e) { }
    }
}

public class OwnedModel : TwoWayModel
{
    public object Owner;
}

public static class Lifetime
{
    private const System.Reflection.BindingFlags PrivateInstance = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;

    public static void Collect()
    {
        for (int i = 0; i < 3; i++)
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
        }
    }

    public static void AssertCollected(WeakReference reference, string name)
    {
        Collect();
        if (reference.IsAlive)
            throw new Exception(name + "" is still alive"");
    }

    public static void AssertListeners(int expected, object source, string when)
    {
        int count = 0;
        if (source is TwoWayModel)
        {
            var handlers = (Delegate)typeof(TwoWayModel).GetField(""PropertyChanged"", PrivateInstance).GetValue(source);
            count = handlers == null ? 0 : handlers.GetInvocationList().Length;
        }
        else
        {
            var callbacks = (System.Collections.IDictionary)typeof(DependencyObject).GetField(""_callbacks"", PrivateInstance).GetValue(source);
            foreach (System.Collections.ICollection list in callbacks.Values)
                count += list.Count;
        }
        if (count != expected)
            throw new Exception($""Expected {expected} listener(s) {when}, got {count}"");
    }

    public static void ForgetDetail(TwoWayModel model)
    {
        typeof(TwoWayModel).GetField(""_detail"", PrivateInstance).SetValue(model, null);
    }
}
";

        private const string Template = @"<ContentControl>
            <ContentControl.ContentTemplate>
                <DataTemplate x:DataType='dll:{0}'>
                    <StackPanel>{1}</StackPanel>
                </DataTemplate>
            </ContentControl.ContentTemplate>
        </ContentControl>";

        [TestMethod]
        [DataRow("{x:Bind Model.Detail.Name, Mode=OneWay}", true)]
        [DataRow("{x:Bind Model.Detail.Name, Mode=OneWay}", false)]
        [DataRow("{x:Bind Model.Detail.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}", true)]
        [DataRow("{x:Bind SameText(Model.Detail.Name), Mode=OneWay}", true)]
        public void LongLivedSource_DoesNotKeepPageAndParentSourceAlive(string binding, bool parentHoldsPage)
        {
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                $"<TextBox Text='{binding}'/>",
                $@"
                var detail = new TwoWayModel {{ Name = ""A"" }};
                TextBox target = PageFactory.Create(detail, {(parentHoldsPage ? "true" : "false")}, out WeakReference page, out WeakReference model);

                Lifetime.AssertCollected(page, ""The page"");
                Lifetime.AssertCollected(model, ""The model"");

                // Nothing needs the listener anymore, so the next change removes it.
                detail.Name = ""C"";
                Lifetime.AssertListeners(0, detail, ""after the page is gone"");
                GC.KeepAlive(detail);
                GC.KeepAlive(target);",
                LifetimeHelpers + @"
public static class PageFactory
{
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    public static TextBox Create(TwoWayModel detail, bool modelHoldsPage, out WeakReference pageReference, out WeakReference modelReference)
    {
        var model = new OwnedModel { Detail = detail };
        var page = new TwoWayEnumBindingPage { Model = model };
        model.Owner = modelHoldsPage ? page : null;
        var target = new TextBox();
        ((IComponentConnector)page).GetBindingConnector(1, page).Connect(2, target);
        page.RaiseLoading();

        detail.Name = ""B"";
        if (target.Text != ""B"")
            throw new Exception($""The binding isn't live, got '{target.Text}'"");

        pageReference = new WeakReference(page);
        modelReference = new WeakReference(model);
        return target;
    }
}");
        }

        [TestMethod]
        public void LongLivedSource_DoesNotKeepNamedElementOfOtherBindingAlive()
        {
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                @"<StackPanel>
                    <TextBox x:Name='SourceBox'/>
                    <TextBox Text='{x:Bind SourceBox.Text, Mode=OneWay}'/>
                    <TextBox Text='{x:Bind Model.Name, Mode=OneWay}'/>
                </StackPanel>",
                @"
                var shared = new TwoWayModel { Name = ""A"" };
                PageFactory.Create(shared, out WeakReference page, out WeakReference box);

                Lifetime.AssertCollected(page, ""The page"");
                Lifetime.AssertCollected(box, ""The named element"");

                shared.Name = ""C"";
                Lifetime.AssertListeners(0, shared, ""after the page is gone"");
                GC.KeepAlive(shared);",
                LifetimeHelpers + @"
public static class PageFactory
{
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    public static void Create(TwoWayModel shared, out WeakReference pageReference, out WeakReference boxReference)
    {
        var page = new TwoWayEnumBindingPage { Model = shared };
        var box = new TextBox { Text = ""A"" };
        var boxTarget = new TextBox();
        var sharedTarget = new TextBox();

        // An event handler is enough for an element to hold its page.
        box.LostFocus += page.OnLostFocus;

        ((IComponentConnector)page).Connect(2, box);
        var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
        bindings.Connect(2, box);
        bindings.Connect(3, boxTarget);
        bindings.Connect(4, sharedTarget);
        page.RaiseLoading();

        box.Text = ""B"";
        shared.Name = ""B"";
        if (boxTarget.Text != ""B"" || sharedTarget.Text != ""B"")
            throw new Exception($""The bindings aren't live, got '{boxTarget.Text}' and '{sharedTarget.Text}'"");

        pageReference = new WeakReference(page);
        boxReference = new WeakReference(box);
    }
}");
        }

        [TestMethod]
        [DataRow("TwoWayModel", "{x:Bind Name, Mode=OneWay}", "item.Name = \"B\";")]
        [DataRow("CustomStructHost", "{x:Bind Width, Mode=OneWay}", "item.Width = 2;")]
        public void LongLivedTemplateItem_RemovesListenerOnceBindingsAreGone(string itemType, string binding, string change)
        {
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                string.Format(Template, itemType, $"<ContentControl Content='{binding}'/>"),
                $@"
                var item = new {itemType}();
                WeakReference bindings = TemplateFactory.Create(item);
                Lifetime.AssertListeners(1, item, ""while the template is used"");
                Lifetime.AssertCollected(bindings, ""The bindings object"");

                {change}
                Lifetime.AssertListeners(0, item, ""after the template is gone"");
                GC.KeepAlive(item);",
                LifetimeHelpers + @"
public static class TemplateFactory
{
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    public static WeakReference Create(object item)
    {
        var root = new StackPanel();
        var bindings = ((IComponentConnector)new TwoWayEnumBindingPage()).GetBindingConnector(3, root);
        bindings.Connect(3, root);
        bindings.Connect(4, new ContentControl());
        root.RaiseDataContextChanged(item);
        return new WeakReference(bindings);
    }
}");
        }

        [TestMethod]
        public void LongLivedCollection_RemovesAllListenersAtItsFirstEvent()
        {
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                "<TextBox Text='{x:Bind Model.Items[0].Name, Mode=OneWay}'/>",
                @"
                var items = new System.Collections.ObjectModel.ObservableCollection<TwoWayModel> { new TwoWayModel { Name = ""A"" } };

                // A collection can only be changed by a handler of its own event while that is the only handler.
                items.CollectionChanged += (s, e) => { if (items.Count == 2) items.Add(new TwoWayModel()); };

                WeakReference page = PageFactory.Create(items);
                Lifetime.AssertCollected(page, ""The page"");

                // This raises PropertyChanged first, which has to remove the CollectionChanged handler too.
                items.Add(new TwoWayModel());
                if (items.Count != 3)
                    throw new Exception($""Expected 3 items, got {items.Count}"");",
                LifetimeHelpers + @"
public static class PageFactory
{
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    public static WeakReference Create(System.Collections.ObjectModel.ObservableCollection<TwoWayModel> items)
    {
        var page = new TwoWayEnumBindingPage { Model = new TwoWayModel { Items = items } };
        var target = new TextBox();
        ((IComponentConnector)page).GetBindingConnector(1, page).Connect(2, target);
        page.RaiseLoading();

        items[0] = new TwoWayModel { Name = ""B"" };
        if (target.Text != ""B"")
            throw new Exception($""The binding isn't live, got '{target.Text}'"");
        return new WeakReference(page);
    }
}");
        }

        [TestMethod]
        public void LiveBindings_ListenOnlyToTheirCurrentSources()
        {
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                "<TextBox Text='{x:Bind Model.Detail.Name, Mode=OneWay}'/>",
                @"
                var first = new TwoWayModel { Name = ""first"" };
                var second = new TwoWayModel { Name = ""second"" };
                var model = new TwoWayModel { Detail = first };
                var page = new TwoWayEnumBindingPage { Model = model };
                var target = new TextBox();
                ((IComponentConnector)page).GetBindingConnector(1, page).Connect(2, target);
                page.RaiseLoading();
                Lifetime.AssertListeners(1, first, ""on the first source"");

                model.Detail = second;
                Lifetime.AssertListeners(0, first, ""on the replaced source"");
                Lifetime.AssertListeners(1, second, ""on the new source"");

                model.Detail = null;
                Lifetime.AssertListeners(0, second, ""after the source is set to null"");

                model.Detail = first;
                page.StopTracking();
                page.StopTracking();
                Lifetime.AssertListeners(0, first, ""after StopTracking"");
                Lifetime.AssertListeners(0, model, ""after StopTracking"");
                Lifetime.AssertListeners(0, page, ""after StopTracking"");

                first.Name = ""changed"";
                if (target.Text != ""first"")
                    throw new Exception($""Expected no update after StopTracking, got '{target.Text}'"");

                page.UpdateBindings();
                page.UpdateBindings();
                Lifetime.AssertListeners(1, first, ""after Update"");
                Lifetime.AssertListeners(1, model, ""after Update"");
                Lifetime.AssertListeners(1, page, ""after Update"");

                first.Name = ""last"";
                if (target.Text != ""last"")
                    throw new Exception($""Expected an update after tracking restarts, got '{target.Text}'"");
                GC.KeepAlive(page);",
                LifetimeHelpers);
        }

        [TestMethod]
        public void LiveBindings_KeepTheirSourcesAlive()
        {
            // A source can be an object that only the bindings hold, such as a wrapper created by a property getter.
            TwoWayBindingReentrancyTests.RunCompiledScenario(
                "<TextBox Text='{x:Bind Model.Detail.Name, Mode=OneWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                WeakReference detail = PageFactory.Connect(page);

                Lifetime.Collect();
                if (!detail.IsAlive)
                    throw new Exception(""The source is gone while its bindings are in use"");
                GC.KeepAlive(page);",
                LifetimeHelpers + @"
public static class PageFactory
{
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    public static WeakReference Connect(TwoWayEnumBindingPage page)
    {
        page.Model = new TwoWayModel { Detail = new TwoWayModel { Name = ""A"" } };
        ((IComponentConnector)page).GetBindingConnector(1, page).Connect(2, new TextBox());
        page.RaiseLoading();

        var detail = new WeakReference(page.Model.Detail);
        Lifetime.ForgetDetail(page.Model);
        return detail;
    }
}");
        }

        [TestMethod]
        [DataRow(CodeGenLanguage.CSharp, @"private class \w+_BindingsTracking\b", @"private [\w.:]+ cache_(\w+) = null;", @"else if \(sender is [\w.:]+ source\)\s*\{\s*\(\([\w.:]+\)source\)\.PropertyChanged -= PropertyChanged_Model_Detail;", @"else\s*\{\s*sender\.UnregisterPropertyChangedCallback\([\w.:]+\.TextProperty, tokenDPC_SourceBox_Text\);")]
        [DataRow(CodeGenLanguage.VisualBasic, @"Private Class \w+_BindingsTracking\b", @"Private cache_(\w+) As [\w.]+ = Nothing", @"Else\s*Dim source As [\w.]+ = TryCast\(sender, [\w.]+\)\s*If source IsNot Nothing Then\s*RemoveHandler DirectCast\(source, [\w.]+\)\.PropertyChanged, AddressOf PropertyChanged_Model_Detail\s", @"Else\s*sender\.UnregisterPropertyChangedCallback\([\w.]+\.TextProperty, tokenDPC_SourceBox_Text\)")]
        public void GeneratedTrackingObject_HasNoStrongSources(object language, string trackingClass, string sourceField, string removesHandler, string removesCallback)
        {
            string code = TwoWayBindingReentrancyTests.GenerateForScenario(
                @"<StackPanel>
                    <TextBox x:Name='SourceBox'/>
                    <TextBox Text='{x:Bind SourceBox.Text, Mode=OneWay}'/>
                    <TextBox Text='{x:Bind Model.Detail.Name, Mode=OneWay}'/>
                </StackPanel>",
                (CodeGenLanguage)language);

            Match tracking = Regex.Match(code, trackingClass);
            Assert.IsTrue(tracking.Success, code);
            string bindingsPart = code.Substring(0, tracking.Index);
            string trackingPart = code.Substring(tracking.Index);

            Assert.AreEqual(3, Regex.Matches(bindingsPart, sourceField).Count, $"The bindings object has to hold the sources:{Environment.NewLine}{code}");
            Assert.AreEqual(0, Regex.Matches(trackingPart, sourceField).Count, $"The tracking object must not hold any source:{Environment.NewLine}{code}");
            Assert.IsTrue(Regex.IsMatch(trackingPart, removesHandler), $"The handler has to be removed when the bindings are gone:{Environment.NewLine}{code}");
            Assert.IsTrue(Regex.IsMatch(trackingPart, removesCallback), $"The callback has to be removed when the bindings are gone:{Environment.NewLine}{code}");
        }
    }
}
