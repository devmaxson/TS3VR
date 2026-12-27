from extract_ts3_hand_mesh import index, names, resource
MODEL=0x01661233
MOTIFS = """
books diamond frypan flower fishrod lightbulb heart briefcase
caduceus ghost beakers camera butterflies cookbook bike chatting
award flames globe easel house musicnotes baseball babybottle
engagement flowerpot computer ladybug astronaut inkwell emerald bathtub
""".split()
GEM = 0x375553
IMAGE = 0x00B2D882
CELL = 96


def collect(packages):
    selected = {'balloon_' + name for name in MOTIFS}
    result = {}
    for stem in ('FullBuild0', 'FullBuild2', 'DeltaBuild0', 'DeltaBuild2'):
        path = packages / (stem + '.package')
        if not path.is_file():
            continue
        entries = index(path)
        keys = {}
        for entry in entries:
            if entry['type'] == 0x0166038C and 8 < entry['size']:
                keys.update(names(resource(path, entry)))
        for entry in entries:
            label = keys.get(entry['instance'], '').split('_0x')[0]
            if entry['type'] == MODEL and entry['group'] == 1 and entry['instance'] == GEM:
                result['PlumbBob'] = path, entry
            elif entry['type'] == IMAGE and label in selected:
                result[label] = path, entry
    return result


