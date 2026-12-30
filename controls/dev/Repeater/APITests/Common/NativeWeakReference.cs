// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;
using System.Runtime.InteropServices;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common
{
    // Weak reference to the native object behind a projected one. System.WeakReference only tells when the C# wrapper is
    // gone. The native object lives on until the finalizer has released it and the UI thread has processed that release.
    // Use it on the UI thread.
    internal sealed class NativeWeakReference : IDisposable
    {
        // IWeakReferenceSource: IUnknown's 3 slots, then GetWeakReference 3. IWeakReference: IUnknown's 3 slots, then Resolve 3.
        private const int GetWeakReferenceSlot = 3;
        private const int ResolveSlot = 3;

        private static readonly Guid IID_IWeakReferenceSource = new Guid("00000038-0000-0000-C000-000000000046");
        private static readonly Guid IID_IInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");

        private IntPtr _weakReference;

        public unsafe NativeWeakReference(object projected)
        {
            int hr = ((WinRT.IWinRTObject)projected).NativeObject.TryAs(IID_IWeakReferenceSource, out IntPtr source);
            Verify.IsTrue(hr >= 0 && source != IntPtr.Zero, "The object supports native weak references.");
            try
            {
                IntPtr weakReference = IntPtr.Zero;
                hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(IntPtr**)source)[GetWeakReferenceSlot])(source, &weakReference);
                Verify.AreEqual(0, hr, "IWeakReferenceSource.GetWeakReference HRESULT");
                _weakReference = weakReference;
            }
            finally
            {
                Marshal.Release(source);
            }
        }

        public unsafe bool IsAlive
        {
            get
            {
                Guid iid = IID_IInspectable;
                IntPtr resolved = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, Guid*, IntPtr*, int>)(*(IntPtr**)_weakReference)[ResolveSlot])(_weakReference, &iid, &resolved);
                Verify.AreEqual(0, hr, "IWeakReference.Resolve HRESULT");
                if (resolved != IntPtr.Zero)
                {
                    Marshal.Release(resolved);
                    return true;
                }

                // Only a successful call without an object means that the object is gone. A failed call proves nothing.
                return hr != 0;
            }
        }

        public void Dispose()
        {
            if (_weakReference != IntPtr.Zero)
            {
                Marshal.Release(_weakReference);
                _weakReference = IntPtr.Zero;
            }
        }
    }
}
