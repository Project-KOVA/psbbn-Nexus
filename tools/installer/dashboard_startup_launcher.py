from dashboard_startup_payload import sha

BASE_LAUNCHER = 'ed89fc00afc9b31a7548e2e96a0058c78ad9315c7f963ba302ff90de40bd818c'


def launcher(original):
    if sha(original) != BASE_LAUNCHER:
        raise ValueError('Expected the current splash-handoff launcher')
    for old, new in ((b'NEXUS_SPLASH_GATE=1 ./bn', b'NEXUS_SPLASH_GATE=1 NEXUS_BOOTTRACE=1 ./bn'),
                     (b"cd /opt0/bn; ./bn >", b"cd /opt0/bn; NEXUS_BOOTTRACE=1 ./bn >")):
        if original.count(old) != 1:
            raise ValueError('Unexpected dashboard launch path')
        original = original.replace(old, new)
    return original
