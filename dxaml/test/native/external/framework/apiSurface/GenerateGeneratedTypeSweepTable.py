# Copyright (c) Microsoft Corporation. All rights reserved.
# Licensed under the MIT License. See LICENSE in the project root for license information.
#
# Regenerates GeneratedTypeSweepTable.h from the generated DXaml class headers
# (dxaml\xcp\dxaml\lib\winrtgeneratedclasses\*.g.h). The test never includes product headers; it only uses the data
# below: each generated class's internal class IID (the "__<Type>_GUID" define), its runtime class name and the
# composable factory methods of the public types.
#
# Usage (from the repo root): python dxaml\test\native\external\framework\apiSurface\GenerateGeneratedTypeSweepTable.py

import glob
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..', '..', '..'))
GENERATED = os.path.join(REPO, 'dxaml', 'xcp', 'dxaml', 'lib', 'winrtgeneratedclasses')
FACTORIES = os.path.join(REPO, 'dxaml', 'xcp', 'dxaml', 'lib', 'Factories.g.cpp')
OUTPUT = os.path.join(HERE, 'GeneratedTypeSweepTable.h')

# Composing these creates process-level objects (a top-level window, an island or a second Application).
COMPOSE_EXCLUSIONS = {
    'Microsoft.UI.Xaml.Window': 'creates a top-level desktop window',
    'Microsoft.UI.Xaml.XamlIsland': 'creates a live XAML island',
    'Microsoft.UI.Xaml.Application': 'process singleton owned by the test host',
    'Microsoft.UI.Xaml.Hosting.DesktopWindowXamlSource': 'creates a XAML island bound to a host window (composing it terminates the test host)',
}

# Owner element for an automation peer whose owner interface is not a default-activatable class.
OWNER_FALLBACKS = {
    'Microsoft.UI.Xaml.FrameworkElement': 'Microsoft.UI.Xaml.Controls.Button',
    'Microsoft.UI.Xaml.Controls.Primitives.ButtonBase': 'Microsoft.UI.Xaml.Controls.Button',
    'Microsoft.UI.Xaml.Controls.Primitives.RangeBase': 'Microsoft.UI.Xaml.Controls.Slider',
    'Microsoft.UI.Xaml.Controls.Primitives.Selector': 'Microsoft.UI.Xaml.Controls.ListBox',
    'Microsoft.UI.Xaml.Controls.Primitives.SelectorItem': 'Microsoft.UI.Xaml.Controls.ListBoxItem',
    'Microsoft.UI.Xaml.Controls.ListViewBase': 'Microsoft.UI.Xaml.Controls.ListView',
    'Microsoft.UI.Xaml.Controls.ListViewBaseHeaderItem': 'Microsoft.UI.Xaml.Controls.ListViewHeaderItem',
}

# Parent element for an item automation peer: a plain ItemsControl creates no automation peer.
ITEM_PARENT_FALLBACKS = {
    'Microsoft.UI.Xaml.Controls.ItemsControl': 'Microsoft.UI.Xaml.Controls.ListBox',
    'Microsoft.UI.Xaml.Controls.Selector': 'Microsoft.UI.Xaml.Controls.ListBox',
}


def read(path):
    with open(path, encoding='utf-8-sig', errors='replace') as f:
        return f.read()


def runtime_class_of(abi_name):
    # ABI::Microsoft::UI::Xaml::Controls::IButton -> Microsoft.UI.Xaml.Controls.Button
    parts = abi_name.split('::')[1:]
    return '.'.join(parts[:-1] + [parts[-1][1:]])


def main():
    creation_map = re.findall(r'L"([^"]+)"\), &DirectUI::CreateActivationFactory_(\w+)\)', read(FACTORIES))
    served = set(name for name, _ in creation_map)
    generated_creators = set()
    for source_file in glob.glob(os.path.join(GENERATED, '*.g.cpp')):
        generated_creators.update(re.findall(r'IActivationFactory\* CreateActivationFactory_(\w+)\(\)', read(source_file)))
    generated_factories = sorted(name for name, creator in creation_map if creator in generated_creators)
    types = []
    activatable = set()
    composables = []

    for header in sorted(glob.glob(os.path.join(GENERATED, '*.g.h'))):
        text = read(header)
        source = read(header[:-2] + '.cpp') if os.path.exists(header[:-2] + '.cpp') else ''
        for match in re.finditer(r'#define __(\w+)_GUID "([0-9a-fA-F-]+)"', text):
            name, guid = match.group(1), match.group(2)
            class_name = re.search(r'INSPECTABLE_CLASS\(L"([^"]+)"\)', text)
            runtime_class = class_name.group(1) if class_name and class_name.group(1) in served else ''
            creator = re.search(r'CreateActivationFactory_%s\(\)\s*\{\s*RRETURN\(([^;]*)\);' % name, source)
            factory_base = re.search(r'class __declspec\(novtable\) %sFactory\s*:\s*public ([\w:<>]+)' % name, text)
            is_abstract = (creator is not None and 'ctl::AbstractActivationFactory' in creator.group(1)) or \
                (factory_base is not None and 'Abstract' in factory_base.group(1))
            can_activate = bool(runtime_class) and not is_abstract and creator is not None
            if can_activate:
                activatable.add(runtime_class)
            types.append((name, runtime_class, guid.lower(), can_activate))

        for method in re.finditer(r'IFACEMETHOD\((CreateInstance\w*)\)\(([^;]*)\);', text):
            method_name, parameters = method.group(1), ' '.join(method.group(2).split())
            if 'pOuter' not in parameters:
                continue
            start = text.rfind('class __declspec(novtable)', 0, method.start())
            factory_class = re.match(r'class __declspec\(novtable\) (\w+)', text[start:]).group(1)
            interface = re.search(r'INTERFACE_ENTRY\(%s, (ABI::[\w:]+Factory)\)' % factory_class, text)
            class_name = re.search(r'INSPECTABLE_CLASS\(L"([^"]+)"\)', text)
            if not interface or not class_name or class_name.group(1) not in served:
                continue
            kind = None
            owner = ''
            if parameters.startswith('_In_opt_ IInspectable* pOuter, _Outptr_ IInspectable** ppInner'):
                kind = 'plain'
            elif method_name == 'CreateInstanceWithOwner':
                kind = 'owner'
                owner = runtime_class_of(re.match(r'_In_ ([\w:]+)\* pOwner', parameters).group(1))
            elif method_name == 'CreateInstanceWithParentAndItem':
                kind = 'item'
                parent_peer = runtime_class_of(re.search(r'_In_ ([\w:]+)\* pParent', parameters).group(1))
                owner = parent_peer.replace('.Automation.Peers.', '.Controls.').replace('AutomationPeer', '')
            if kind is None or class_name.group(1) in COMPOSE_EXCLUSIONS:
                continue
            if kind == 'item':
                owner = ITEM_PARENT_FALLBACKS.get(owner, owner)
            entry = (kind, interface.group(1), method_name, class_name.group(1), owner)
            if entry in composables:
                continue
            composables.append(entry)

    def resolve_owner(owner):
        if owner in activatable:
            return owner
        if owner.replace('.Controls.', '.Controls.Primitives.') in activatable:
            return owner.replace('.Controls.', '.Controls.Primitives.')
        return OWNER_FALLBACKS.get(owner, owner)

    lines = [
        '// Copyright (c) Microsoft Corporation. All rights reserved.',
        '// Licensed under the MIT License. See LICENSE in the project root for license information.',
        '//',
        '// NOTE: generated by GenerateGeneratedTypeSweepTable.py from dxaml\\xcp\\dxaml\\lib\\winrtgeneratedclasses\\*.g.h.',
        '// Do not edit by hand; rerun the script after the generated classes change.',
        '',
        '#pragma once',
        '',
        '// One row per generated DXaml class: internal class name, runtime class name served by Microsoft.UI.Xaml.dll',
        '// (empty for internal classes), internal class IID (the class\'s __declspec(uuid)) and whether the class\'s',
        '// activation factory implements ActivateInstance.',
        '#define GENERATED_TYPE_SWEEP_TYPES(X) \\',
    ]
    for name, runtime_class, guid, can_activate in types:
        lines.append('    X(L"%s", L"%s", L"{%s}", %s) \\' % (name, runtime_class, guid, 'true' if can_activate else 'false'))
    lines.append('')
    lines.append('')
    lines.append('// Composable factories: X(factory interface, factory method, runtime class).')
    lines.append('#define GENERATED_TYPE_SWEEP_COMPOSABLES(X) \\')
    for kind, interface, method_name, runtime_class, owner in composables:
        if kind == 'plain':
            lines.append('    X(%s, %s, L"%s") \\' % (interface, method_name, runtime_class))
    lines.append('')
    lines.append('')
    lines.append('// Automation peer factories that take an owner element: X(factory interface, factory method, runtime class, owner class).')
    lines.append('#define GENERATED_TYPE_SWEEP_OWNED_PEERS(X) \\')
    for kind, interface, method_name, runtime_class, owner in composables:
        if kind == 'owner':
            lines.append('    X(%s, %s, L"%s", L"%s") \\' % (interface, method_name, runtime_class, resolve_owner(owner)))
    lines.append('')
    lines.append('')
    lines.append('// Item automation peer factories: X(factory interface, factory method, runtime class, class whose peer is the parent).')
    lines.append('#define GENERATED_TYPE_SWEEP_ITEM_PEERS(X) \\')
    for kind, interface, method_name, runtime_class, owner in composables:
        if kind == 'item':
            lines.append('    X(%s, %s, L"%s", L"%s") \\' % (interface, method_name, runtime_class, resolve_owner(owner)))
    lines.append('')

    lines.append('')
    lines.append('// Every runtime class whose activation factory is a generated class served by Microsoft.UI.Xaml.dll: X(runtime class).')
    lines.append('#define GENERATED_TYPE_SWEEP_FACTORIES(X) \\')
    for runtime_class in generated_factories:
        lines.append('    X(L"%s") \\' % runtime_class)
    lines.append('')

    with open(OUTPUT, 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('\n'.join(lines) + '\n')
    print('%d types, %d composable factory methods -> %s' % (len(types), len(composables), OUTPUT))


if __name__ == '__main__':
    main()
