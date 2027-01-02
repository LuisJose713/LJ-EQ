"""Generate a review-only unified diff, never a driver package."""
from difflib import unified_diff
import re


def extension_review_patch(text, review):
    """Anchor the reviewed EFX and AddComponent changes to their source sections."""
    original = text.splitlines()
    section = None
    efx = []
    component = []
    registration = review['component_registration']
    new_section = registration[0][1:-1].casefold()
    for index, raw in enumerate(original):
        line = raw.split(';', 1)[0].strip()
        if line.startswith('[') and line.endswith(']'):
            section = line[1:-1].casefold()
            if section == new_section:
                raise ValueError('LJ-EQ component section already exists')
        elif section == review['render_addreg_section'].casefold() and line == review['replace_render_line']['before']:
            efx.append(index)
        elif section == review['add_component_section'].casefold() and re.fullmatch(
                r'AddComponent\s*=\s*RealtekAPO,,RealtekAPO_Install', line, re.I):
            component.append(index)
    if len(efx) != 1 or len(component) != 1:
        raise ValueError('ambiguous review patch anchors')
    changed = []
    for index, raw in enumerate(original):
        if index == efx[0]:
            body, separator, comment = raw.partition(';')
            trailing = body[len(body.rstrip()):]
            suffix = review['replace_render_line']['after'][len(review['replace_render_line']['before']):]
            changed.append(body.rstrip() + suffix + trailing + separator + comment)
            changed.extend((review['add_render_context_line'], review['add_render_user_store_line'],
                            review['add_render_volatile_store_line']))
        else:
            changed.append(raw)
        if index == component[0]:
            changed.append(review['add_component_line'])
    changed.extend(['', *registration])
    return '\n'.join(unified_diff(original, changed, fromfile='OEM-original.inf',
                                  tofile='OEM-review-only.inf', lineterm='')) + '\n'


def scoped_render_review(text, sections, review, topology):
    """Propose an OEM source change for one model and render reference only.

    This is not a second extension. Only the matched model row changes in the
    existing source. A private copy of its install sections redirects one
    reference to a copy of the complete OEM group. The driver vendor must
    confirm that this private group name and interface mapping are supported.
    """
    install = review['install_section']
    hardware = review['hardware_id']
    group = review['render_group']
    target = 'LJEQ_Render_Install'
    scoped_reg = 'LJEQ_Render_AddReg'
    scoped_group = 'LJEQ_Render_FX'
    if any(name.casefold() in text.casefold() for name in
           (target, scoped_reg, scoped_group, 'LJEQAPO')):
        raise ValueError('review names already in use')
    if not re.fullmatch(r'[A-Za-z][A-Za-z0-9_]{0,127}', topology):
        raise ValueError('unrecognized topology reference')
    if any(name.startswith(install + '.') and name not in
           (install + '.hw', install + '.components') for name in sections):
        raise ValueError('additional install sections require OEM review')
    original = text.splitlines()
    changed = original.copy()
    in_models = False
    replacements = 0
    model = re.compile(r'([^=]+?=\s*)' + re.escape(install) + r'(\s*,\s*' +
                       re.escape(hardware) + r'\s*(?:;.*)?)', re.I)
    for index, line in enumerate(original):
        body = line.split(';', 1)[0].strip()
        if body.startswith('[') and body.endswith(']'):
            in_models = body[1:-1].casefold().startswith('deviceextensions.ntamd64.')
        elif in_models and body and (match := model.fullmatch(line)):
            changed[index] = match[1] + target + match[2]
            replacements += 1
    if replacements != 1:
        raise ValueError('ambiguous OEM model redirection')

    # Never override a shared value a second time. Rewrite the unique
    # mapping in the model-specific copy and leave all sibling mappings alone.
    lines = sections[review['render_addreg_section'].casefold()]
    key = re.compile(r'HKR\s*,\s*"?InterfaceSetting"?\s*,\s*"?' + re.escape(topology) + r'"?\s*,', re.I)
    selected = [i for i, line in enumerate(lines) if key.match(line)]
    if len(selected) != 1 or lines[selected[0]].casefold() != (
            f'HKR,InterfaceSetting,{topology},0x10008,"{group}"').casefold():
        raise ValueError('conflicting render topology mappings')
    mapping = lines.copy()
    mapping[selected[0]] = mapping[selected[0]].rsplit(',', 1)[0] + ',"' + scoped_group + '"'
    prefix = 'HKR,InterfaceSetting\\' + group + '\\'
    replacement = 'HKR,InterfaceSetting\\' + scoped_group + '\\'

    def local(row):
        if not row.casefold().startswith(prefix.casefold()):
            raise ValueError('unexpected render group path')
        return replacement + row[len(prefix):]

    chain = review['replace_render_line']
    extra = []
    for row in lines:
        if row.endswith('\\') or not row.casefold().startswith('hkr,'):
            raise ValueError('unsupported OEM AddReg syntax')
        if row == chain['before']:
            extra.append(local(chain['after']))
            extra.extend(local(review[name]) for name in
                         ('add_render_context_line', 'add_render_user_store_line',
                          'add_render_volatile_store_line'))
        elif row.casefold().startswith(prefix.casefold()):
            extra.append(local(row))
        elif group.casefold() in row.casefold() and not re.fullmatch(
                r'HKR,InterfaceSetting,[^,]+,0x10008,"' + re.escape(group) + '"', row, re.I):
            raise ValueError('unrecognized reference to the shared render group')
    if lines.count(chain['before']) != 1:
        raise ValueError('ambiguous scoped EFX chain')
    components = sections[install + '.components']
    if sum(bool(re.fullmatch(r'AddComponent\s*=\s*RealtekAPO,,RealtekAPO_Install', row, re.I))
           for row in components) != 1:
        raise ValueError('ambiguous OEM component')
    changed.extend(['', f'[{target}]', f'AddReg = {scoped_reg}'])
    if install + '.hw' in sections:
        changed.extend(['', f'[{target}.HW]', *sections[install + '.hw']])
    changed.extend(['', f'[{target}.Components]', *components, review['add_component_line'],
                    '', *review['component_registration'], '', f'[{scoped_reg}]',
                    *mapping, *extra])
    return '\n'.join(unified_diff(original, changed, fromfile='OEM-original.inf',
                                  tofile='OEM-scoped-review-only.inf', lineterm='')) + '\n'
