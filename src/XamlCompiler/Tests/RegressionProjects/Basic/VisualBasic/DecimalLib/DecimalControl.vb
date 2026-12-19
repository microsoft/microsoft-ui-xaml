' Copyright (c) Microsoft Corporation.
' Licensed under the MIT License.

Imports Microsoft.UI.Xaml
Imports Microsoft.UI.Xaml.Controls

' GH #10776: decimal properties set from XAML text.
Public Class DecimalControl
    Inherits Control

    Public Shared ReadOnly DecimalValueProperty As DependencyProperty =
        DependencyProperty.Register("DecimalValue", GetType(Decimal), GetType(DecimalControl), New PropertyMetadata(0D))

    Public Property DecimalValue As Decimal
        Get
            Return CDec(GetValue(DecimalValueProperty))
        End Get
        Set(value As Decimal)
            SetValue(DecimalValueProperty, value)
        End Set
    End Property

    Public Property NullableDecimalValue As Decimal?
End Class
