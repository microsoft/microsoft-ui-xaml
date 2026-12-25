// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Runtime.InteropServices;

namespace InkLab
{
    // The public IXP projection this sample references has no CompositionEngine type, but the shipped
    // dcompi.dll implements it (registered in app.manifest). Call the statics through the ABI instead.
    internal static class CompositionEngineInterop
    {
        private const string ClassName = "Microsoft.UI.Composition.CompositionEngine";
        private static readonly Guid IID_ICompositionEngineStatics = new("6CCF1385-C6C7-54D8-ACA1-E7D66CFEE704");

        // Vtable slots after IUnknown (0-2) and IInspectable (3-5).
        private const int SlotTrySetProcessEngine = 6;
        private const int SlotGetForSystemEngine = 7;

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int TrySetProcessEngineFn(IntPtr self, int engineType, out byte result);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int GetForSystemEngineFn(IntPtr self, IntPtr compositionObject, out IntPtr result);

        [DllImport("combase.dll", PreserveSig = true)]
        private static extern int RoGetActivationFactory(IntPtr activatableClassId, ref Guid iid, out IntPtr factory);

        [DllImport("combase.dll", CharSet = CharSet.Unicode, PreserveSig = true)]
        private static extern int WindowsCreateString(string sourceString, int length, out IntPtr hstring);

        [DllImport("combase.dll", PreserveSig = true)]
        private static extern int WindowsDeleteString(IntPtr hstring);

        private static IntPtr GetStatics()
        {
            Marshal.ThrowExceptionForHR(WindowsCreateString(ClassName, ClassName.Length, out var hstring));
            try
            {
                var iid = IID_ICompositionEngineStatics;
                Marshal.ThrowExceptionForHR(RoGetActivationFactory(hstring, ref iid, out var factory));
                return factory;
            }
            finally
            {
                WindowsDeleteString(hstring);
            }
        }

        private static T GetSlot<T>(IntPtr obj, int slot) where T : Delegate =>
            Marshal.GetDelegateForFunctionPointer<T>(Marshal.ReadIntPtr(Marshal.ReadIntPtr(obj), slot * IntPtr.Size));

        // CompositionEngineType.System == 0.
        public static bool TrySetProcessEngineSystem()
        {
            var statics = GetStatics();
            try
            {
                Marshal.ThrowExceptionForHR(GetSlot<TrySetProcessEngineFn>(statics, SlotTrySetProcessEngine)(statics, 0, out var result));
                return result != 0;
            }
            finally
            {
                Marshal.Release(statics);
            }
        }

        // GetForSystemEngine throws for objects owned by the lifted compositor.
        public static bool IsOnSystemEngine(object compositionObject)
        {
            var statics = GetStatics();
            var abi = WinRT.MarshalInspectable<object>.FromManaged(compositionObject);
            try
            {
                var hr = GetSlot<GetForSystemEngineFn>(statics, SlotGetForSystemEngine)(statics, abi, out var engine);
                if (engine == IntPtr.Zero)
                {
                    return false;
                }
                Marshal.Release(engine);
                return hr >= 0;
            }
            finally
            {
                WinRT.MarshalInspectable<object>.DisposeAbi(abi);
                Marshal.Release(statics);
            }
        }
    }
}
