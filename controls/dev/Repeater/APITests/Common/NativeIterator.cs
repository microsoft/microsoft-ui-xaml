// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common
{
    // Calls Windows.Foundation.Collections.IIterable<T>/IIterator<T> members through the vtable. The C# projection
    // (IEnumerable<T>/IEnumerator<T>) never calls IIterator.GetMany and never reads Current or calls MoveNext past the
    // end, so those native members are only reachable this way.
    internal static class NativeIterator
    {
        // IIterable<T>: IInspectable's 6 slots, then First 6.
        // IIterator<T>: IInspectable's 6 slots, then get_Current 6, get_HasCurrent 7, MoveNext 8, GetMany 9.
        private const int FirstSlot = 6;
        private const int CurrentSlot = 6;
        private const int HasCurrentSlot = 7;
        private const int MoveNextSlot = 8;
        private const int GetManySlot = 9;

        // Returns an owned IIterator<T> pointer; the caller releases it.
        public static unsafe IntPtr First<T>(IEnumerable<T> projected)
        {
            var iid = WinRT.GuidGenerator.CreateIID(typeof(IEnumerable<T>));
            IntPtr iterable = IntPtr.Zero;
            try
            {
                int hr = ((WinRT.IWinRTObject)projected).NativeObject.TryAs(iid, out iterable);
                Verify.IsTrue(hr >= 0 && iterable != IntPtr.Zero, "The collection must be a native IIterable<T>.");
                IntPtr iterator = IntPtr.Zero;
                hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(IntPtr**)iterable)[FirstSlot])(iterable, &iterator);
                if (hr < 0 && iterator != IntPtr.Zero)
                {
                    Marshal.Release(iterator);
                    iterator = IntPtr.Zero;
                }
                Verify.AreEqual(0, hr, "IIterable.First HRESULT");
                Verify.AreNotEqual(IntPtr.Zero, iterator, "IIterable.First returns an iterator.");
                return iterator;
            }
            finally
            {
                if (iterable != IntPtr.Zero)
                {
                    Marshal.Release(iterable);
                }
            }
        }

        // Calls IIterator.GetMany with the given capacity, appends the returned elements and returns their count.
        public static unsafe int GetMany<T>(IntPtr iterator, int capacity, List<T> results, out int hresult)
        {
            var items = new IntPtr[Math.Max(capacity, 1)];
            uint actual = 0;
            fixed (IntPtr* itemsPointer = items)
            {
                hresult = ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr*, uint*, int>)(*(IntPtr**)iterator)[GetManySlot])(
                    iterator, (uint)capacity, itemsPointer, &actual);
            }

            for (int i = 0; i < (int)actual; i++)
            {
                if (items[i] == IntPtr.Zero)
                {
                    results.Add(default(T));
                    continue;
                }

                try
                {
                    results.Add(WinRT.MarshalInspectable<T>.FromAbi(items[i]));
                }
                finally
                {
                    Marshal.Release(items[i]);
                }
            }

            return (int)actual;
        }

        public static unsafe T Current<T>(IntPtr iterator, out int hresult)
        {
            IntPtr current = IntPtr.Zero;
            hresult = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(IntPtr**)iterator)[CurrentSlot])(iterator, &current);
            if (current == IntPtr.Zero)
            {
                return default(T);
            }

            try
            {
                return WinRT.MarshalInspectable<T>.FromAbi(current);
            }
            finally
            {
                Marshal.Release(current);
            }
        }

        public static unsafe bool HasCurrent(IntPtr iterator)
        {
            byte hasCurrent = 0;
            int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)(*(IntPtr**)iterator)[HasCurrentSlot])(iterator, &hasCurrent);
            Verify.AreEqual(0, hr, "IIterator.get_HasCurrent HRESULT");
            return hasCurrent != 0;
        }

        // Returns the HRESULT of IIterator.MoveNext.
        public static unsafe int MoveNext(IntPtr iterator, out bool hasCurrent)
        {
            byte result = 0;
            int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)(*(IntPtr**)iterator)[MoveNextSlot])(iterator, &result);
            hasCurrent = result != 0;
            return hr;
        }
    }
}
