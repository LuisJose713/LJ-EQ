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
            changed.extend((review['add_render_context_line'], review['add_render_user_store_line']))
        else:
            changed.append(raw)
        if index == component[0]:
            changed.append(review['add_component_line'])
    changed.extend(['', *registration])
    return '\n'.join(unified_diff(original, changed, fromfile='OEM-original.inf',
                                  tofile='OEM-review-only.inf', lineterm='')) + '\n'
