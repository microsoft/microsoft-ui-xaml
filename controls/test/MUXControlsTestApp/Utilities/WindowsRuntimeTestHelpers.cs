// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;

namespace MUXControlsTestApp.Utilities
{
    internal static class WindowsRuntimeTestHelpers
    {
        private static readonly Guid IID_IInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
        private const int E_NOINTERFACE = unchecked((int)0x80004002);

        public static unsafe string GetRuntimeClassName(object instance)
        {
#if CSWINRT3_0
            if (!global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.TryGetNativeObject(instance, out void* nativeObject))
            {
                throw new ArgumentException("The object does not wrap a native Windows Runtime object.", nameof(instance));
            }
            IntPtr unknown = (IntPtr)nativeObject;
#else
            var reference = ((global::WinRT.IWinRTObject)instance).NativeObject;
            IntPtr unknown = reference.ThisPtr;
            Marshal.AddRef(unknown);
            GC.KeepAlive(reference);
#endif
            try
            {
                return GetRuntimeClassName(unknown);
            }
            finally
            {
                Marshal.Release(unknown);
            }
        }

        public static string GetActivationFactoryRuntimeClassName(string className)
        {
            IntPtr factory = GetActivationFactory(className);
            try
            {
                return GetRuntimeClassName(factory);
            }
            finally
            {
                Marshal.Release(factory);
            }
        }

        public static unsafe string ActivateInstance(string className)
        {
            IntPtr factory = GetActivationFactory(className);
            IntPtr instance = IntPtr.Zero;
            try
            {
                // IActivationFactory::ActivateInstance follows the six IInspectable slots.
                var activate = (delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(void***)factory)[6];
                Marshal.ThrowExceptionForHR(activate(factory, &instance));
                return instance == IntPtr.Zero ? null : GetRuntimeClassName(instance);
            }
            finally
            {
                if (instance != IntPtr.Zero)
                {
                    Marshal.Release(instance);
                }
                Marshal.Release(factory);
            }
        }

        // Queries the native object behind a projected object for an interface. On success the caller owns 'pointer'.
        // Returns the QueryInterface HRESULT, or E_NOINTERFACE when the object doesn't wrap a native object.
        public static unsafe int TryQueryNativeInterface(object projected, Guid iid, out IntPtr pointer)
        {
            pointer = IntPtr.Zero;
#if CSWINRT3_0
            if (projected == null || !global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.TryGetNativeObject(projected, out void* nativeObject))
            {
                return E_NOINTERFACE;
            }
            try
            {
                return Marshal.QueryInterface((IntPtr)nativeObject, in iid, out pointer);
            }
            finally
            {
                Marshal.Release((IntPtr)nativeObject);
            }
#else
            if (projected is not global::WinRT.IWinRTObject winrtObject || winrtObject.NativeObject == null)
            {
                return E_NOINTERFACE;
            }
            int hr = winrtObject.NativeObject.TryAs(iid, out pointer);
            GC.KeepAlive(projected);
            return hr;
#endif
        }

        // Returns an owned pointer to the given interface of the native object behind a projected object.
        public static IntPtr QueryNativeInterface(object projected, Guid iid)
        {
            Marshal.ThrowExceptionForHR(TryQueryNativeInterface(projected, iid, out IntPtr pointer));
            return pointer;
        }

        // Whether the object wraps a native object (rather than being a managed object, or a CCW for one).
        public static unsafe bool IsNativeObject(object value)
        {
#if CSWINRT3_0
            if (value != null && global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.TryGetNativeObject(value, out void* nativeObject))
            {
                Marshal.Release((IntPtr)nativeObject);
                return true;
            }
            return false;
#else
            return value is global::WinRT.IWinRTObject winrtObject && winrtObject.NativeObject != null;
#endif
        }

        // The managed object for a native IInspectable pointer. Doesn't take ownership of the pointer.
        public static unsafe object ToManaged(IntPtr inspectable)
        {
#if CSWINRT3_0
            return global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.ConvertToManaged((void*)inspectable);
#else
            return global::WinRT.MarshalInspectable<object>.FromAbi(inspectable);
#endif
        }

        // An owned HSTRING for the string; release it with DeleteHString.
        public static IntPtr CreateHString(string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                return IntPtr.Zero;
            }
            Marshal.ThrowExceptionForHR(WindowsCreateString(value, value.Length, out IntPtr hstring));
            return hstring;
        }

        public static void DeleteHString(IntPtr hstring)
        {
            if (hstring != IntPtr.Zero)
            {
                WindowsDeleteString(hstring);
            }
        }

        // The string of an HSTRING. Doesn't take ownership of it.
        public static unsafe string HStringToString(IntPtr hstring)
        {
            if (hstring == IntPtr.Zero)
            {
                return string.Empty;
            }
            char* buffer = WindowsGetStringRawBuffer(hstring, out uint length);
            return new string(buffer, 0, checked((int)length));
        }

        // Returns an owned IActivationFactory pointer; the caller must release it.
        public static unsafe IntPtr GetActivationFactory(string className)
        {
#if CSWINRT3_0
            return (IntPtr)global::WindowsRuntime.InteropServices.WindowsRuntimeActivationFactory.GetActivationFactoryUnsafe(className);
#else
            var factory = global::WinRT.ActivationFactory.Get(className);
            IntPtr pointer = factory.ThisPtr;
            Marshal.AddRef(pointer);
            GC.KeepAlive(factory);
            return pointer;
#endif
        }

        public static unsafe string GetRuntimeClassName(IntPtr unknown)
        {
            Guid iid = IID_IInspectable;
#if CSWINRT3_0
            Marshal.ThrowExceptionForHR(Marshal.QueryInterface(unknown, in iid, out IntPtr inspectable));
#else
            Marshal.ThrowExceptionForHR(Marshal.QueryInterface(unknown, ref iid, out IntPtr inspectable));
#endif
            IntPtr className = IntPtr.Zero;
            try
            {
                // Read the native name, not the managed projection or derived type name.
                var getName = (delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(void***)inspectable)[4];
                Marshal.ThrowExceptionForHR(getName(inspectable, &className));
                char* buffer = WindowsGetStringRawBuffer(className, out uint length);
                return new string(buffer, 0, checked((int)length));
            }
            finally
            {
                WindowsDeleteString(className);
                Marshal.Release(inspectable);
            }
        }

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern unsafe char* WindowsGetStringRawBuffer(IntPtr value, out uint length);

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int WindowsDeleteString(IntPtr value);

        [DllImport("combase.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
        private static extern int WindowsCreateString(string sourceString, int length, out IntPtr hstring);
    }
}
