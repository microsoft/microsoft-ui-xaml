// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    /// <summary>
    /// Codegen tests for TwoWay x:Bind bindings to the fields of a struct that is the data root
    /// of a DataTemplate (GH #9170).
    /// </summary>
    [TestClass]
    public class StructBindingCodegenTests
    {
        TestHelper _testHelper;

        [TestInitialize]
        public void TestInitialize()
        {
            _testHelper = new TestHelper();
        }

        private const string StructTemplate = @"
            <ContentControl>
                <ContentControl.ContentTemplate>
                    <DataTemplate x:DataType='dll:{1}'>
                        {0}
                    </DataTemplate>
                </ContentControl.ContentTemplate>
            </ContentControl>";

        private string GenerateBindings(string templateContent, CodeGenLanguage language, string dataType = "BindStruct")
        {
            string page = String.Format(
                @"<Page x:Class='LibManagedDll.BindPathParserClass'
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:dll='using:LibManagedDll'>{0}</Page>",
                String.Format(StructTemplate, templateContent, dataType));

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "StructBindingCodegen");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static void AssertGenerated(string code, string pattern)
        {
            Assert.IsTrue(Regex.IsMatch(code, pattern),
                String.Format("Generated code does not match '{0}':{1}{2}", pattern, Environment.NewLine, code));
        }

        private static void AssertNotGenerated(string code, string pattern)
        {
            Assert.IsFalse(Regex.IsMatch(code, pattern),
                String.Format("Generated code unexpectedly matches '{0}':{1}{2}", pattern, Environment.NewLine, code));
        }

        [TestMethod]
        public void TwoWayBinding_AssignsStructField_CppWinRT()
        {
            string code = GenerateBindings(
                "<CheckBox Content='{x:Bind Name}' IsChecked='{x:Bind Enabled, Mode=TwoWay}'/>",
                CodeGenLanguage.CppWinRT);

            // A struct field is assigned, not called like a property setter, and it is written into
            // the bindings' stored copy of the data root because GetDataRoot() returns a copy.
            AssertNotGenerated(code, @"GetDataRoot\(\)\.Enabled\(");
            AssertGenerated(code, @"this->_dataRoot\.Enabled = this->obj\d+\.get\(\)\.IsChecked\(\)");
        }

        [TestMethod]
        public void TwoWayBinding_AssignsNestedStructField_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind Inner.Value, Mode=TwoWay}'/>",
                CodeGenLanguage.CppWinRT);

            AssertNotGenerated(code, @"GetDataRoot\(\)\.Inner\.Value\(");
            AssertGenerated(code, @"this->_dataRoot\.Inner\.Value = this->obj\d+\.get\(\)\.Text\(\);");
        }

        [TestMethod]
        public void TwoWayBinding_AssignsStructField_CSharp()
        {
            string code = GenerateBindings(
                "<CheckBox Content='{x:Bind Name}' IsChecked='{x:Bind Enabled, Mode=TwoWay}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.Enabled = ");
        }

        [TestMethod]
        public void TwoWayBinding_DoesNotAssignFieldOfStructCopy_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind Item.Name, Mode=TwoWay}'/>",
                CodeGenLanguage.CppWinRT,
                "BindStructHolder");

            // Item returns a copy of the struct, so assigning its field would compile and lose the value.
            AssertNotGenerated(code, @"Item\(\)\.Name = ");
            AssertNotGenerated(code, @"_dataRoot\.Item");
        }

        [TestMethod]
        public void OneTimeBinding_ReadsStructField_CppWinRT()
        {
            string code = GenerateBindings(
                "<CheckBox IsChecked='{x:Bind Enabled}'/>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"Update_Enabled\(obj\.Enabled, phase\);");
        }
    }
}
