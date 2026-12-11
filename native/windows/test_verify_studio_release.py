"""Portable structural regression check for the release verifier (not Authenticode)."""
import re
import sys
from pathlib import Path

EXPECTED = """param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$PublisherCertificateSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$InstallerSha256,
    [switch]$PrivatePersonalRelease
)"""


def validate(source):
    blocks = list(re.finditer(r'(?m)^param\(', source))
    if len(blocks) != 1 or EXPECTED not in source:
        raise ValueError('Invalid or duplicated release verifier parameter block')
    marker = "$ErrorActionPreference = 'Stop'"
    if source.count(marker) != 1:
        raise ValueError('Duplicated or missing release verifier body')
    if not source.split(EXPECTED, 1)[1].lstrip().startswith(marker):
        raise ValueError('Unexpected code between parameters and verifier body')
    if source.count('Get-AuthenticodeSignature -LiteralPath $path') != 1:
        raise ValueError('Missing or duplicated Authenticode check')
    if source.count('Get-FileHash -LiteralPath $path -Algorithm SHA256') != 2:
        raise ValueError('Missing or duplicated SHA-256 checks')


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name('verify-studio-release.ps1')
    source = path.read_text(encoding='utf-8-sig')
    validate(source)
    print('PASS: current release verifier structure')
    body = source.split(EXPECTED, 1)[1]
    cases = {
        'duplicate body': source + body,
        'duplicate parameter block': source + '\n' + EXPECTED,
        'broken hash parameter': source.replace("{64}$')][string]$InstallerSha256", "{64},", 1),
        'missing Authenticode': source.replace('Get-AuthenticodeSignature -LiteralPath $path', 'Get-Item -LiteralPath $path'),
        'missing hash check': source.replace('Get-FileHash -LiteralPath $path -Algorithm SHA256', 'Get-Item -LiteralPath $path', 1),
    }
    for name, corrupted in cases.items():
        try:
            validate(corrupted)
        except ValueError:
            print('PASS: rejects ' + name)
        else:
            raise AssertionError('Undetected regression: ' + name)


if __name__ == '__main__':
    main()
