// WARNING: Please don't edit this file...

void* winrt_make_BindTestbed_MyInfo()
{
    return winrt::detach_abi(winrt::make<winrt::BindTestbed::factory_implementation::MyInfo>());
}
WINRT_EXPORT namespace winrt::BindTestbed
{
    MyInfo::MyInfo() :
        MyInfo(make<BindTestbed::implementation::MyInfo>())
    {
    }
    winrt::BindTestbed::MyInfo MyInfo::Parse(param::hstring const& value)
    {
        return BindTestbed::implementation::MyInfo::Parse(value);
    }
    hstring MyInfo::BindingAccessKey()
    {
        return BindTestbed::implementation::MyInfo::BindingAccessKey();
    }
}
