"""Derive the VR options LAYO from the installed game's stock OptionsDialog."""
import argparse
import copy
import csv
import json
import struct
from pathlib import Path
import xml.etree.ElementTree as ET

from extract_ts3_hand_mesh import index, resource

LAYOUT = 0x025C95B6
STBL = 0x220557DA
PREFIX = "TS3VR/Options:"


def fnv(text):
    value = 0xcbf29ce484222325
    for byte in text.lower().encode("ascii"):
        value = (value * 0x100000001b3 & 0xffffffffffffffff) ^ byte
    return value


def prop(obj, name):
    return obj.find("prop[@name='%s']" % name)


def children(obj):
    return prop(obj, "Children")


def new_children(obj, items):
    node = children(obj)
    for old in list(node):
        node.remove(old)
    node.extend(items)
    node.set("count", str(len(items)))


def localized(obj, name, key):
    node = prop(obj, name)
    if node is None:
        assert name == "TooltipText"
        node = ET.SubElement(obj,"prop", name=name, propid="0xeec1b00f", type="string")
    node.set("value", PREFIX+key)
    node.set("key", "00000012:00000000:%016x" % fnv(PREFIX+key))


def layout(package):
    source = next(e for e in index(package) if e["type"]==LAYOUT and e["instance"]==fnv("OptionsDialog"))
    graph = ET.fromstring(resource(package,source))
    by_id = {}
    for obj in graph.iter("object"):
        key = prop(obj,"ControlID")
        if key is not None:
            by_id[int(key.get("value"),0)] = obj
    def clone(key):
        return copy.deepcopy(by_id[key])
    def identify(obj, key):
        prop(obj,"ControlID").set("value",hex(key))
        return obj
    def position(obj, rect):
        prop(obj,"Area").set("value",rect)
        return obj
    frame = by_id[0xa83f6206]
    chrome = [obj for obj in children(frame) if prop(obj,"ControlID").get("value")=="0"]
    title = next(obj for obj in chrome if obj.get("cls")=="Text")
    localized(title,"Caption","Title")
    # Use the stock text styles, stretches, decorators, button states, masks and locale fonts.
    template = by_id[0xa83f6210]
    line = children(template)[1]
    section_title = next(obj for obj in children(line) if obj.get("cls")=="Text")
    separator = next(obj for obj in children(line) if obj.get("cls")=="Window")
    text_template = children(clone(0xa83f6220))[0]
    def label(key,rect,uid):
        obj = position(identify(copy.deepcopy(text_template),uid),rect)
        localized(obj,"Caption",key)
        return obj
    def control(original,uid,rect,key):
        obj=position(identify(clone(original),uid),rect)
        if children(obj) is not None: new_children(obj,[])
        values=prop(obj,"ValueList")
        if values is not None:
            obj.remove(values)
        localized(obj,"TooltipText",key+"Tip")
        return obj
    pane = position(identify(copy.deepcopy(template),0x6e760100),"18,60,-25,-65")
    prop(pane,"WindowFlags").set("value","0x00002003")
    items=[]
    def section(key, top):
        text = position(copy.deepcopy(section_title),f"26,{top},574,{top+22}")
        localized(text,"Caption",key)
        items.extend([text,position(copy.deepcopy(separator),f"25,{top+23},573,{top+26}")])

    # Reuse the game's resolution control and its native list, focus and sounds.
    # Both turn selectors have the same location and are mutually exclusive.
    def choice(key, field, title_id, top):
        items.extend([label(key,f"29,{top+4},346,{top+31}",title_id),
                      control(0xa83f6211,field,f"348,{top},570,{top+30}",key)])

    def checkbox(key, uid, top):
        button=control(0xa83f6251,uid,f"26,{top},571,{top+30}",key)
        localized(button,"Caption",key)
        items.append(button)

    section("Controller",7)
    choice("Mirror",0x6e760130,0x6e760150,35)
    choice("WristAngle",0x6e76013e,0x6e76015a,67)
    section("Grab",98)
    for key,uid,area in (("GrabSims",0x6e760138,"26,127,178,157"),
                         ("GrabLive",0x6e760139,"180,127,571,157")):
        box=control(0xa83f6251,uid,area,key)
        localized(box,"Caption",key)
        items.append(box)
    checkbox("GrabBuildBuy",0x6e76013a,156)
    section("PieMenu",188)
    items.extend([label("PieAnchor","29,216,240,239",0x6e760158),
                  control(0xa83f6211,0x6e76013b,"29,239,240,269","PieAnchor"),
                  label("PieSize","248,216,391,239",0x6e760159),
                  control(0xa83f6211,0x6e76013c,"248,239,391,269","PieSize")])
    stick=control(0xa83f6251,0x6e76013d,"399,237,572,269","PieStick")
    localized(stick,"Caption","PieStick")
    items.append(stick)
    section("Navigation",273)
    choice("Mode",0x6e760136,0x6e760156,301)
    choice("Turn",0x6e760133,0x6e760153,333)
    choice("Rate",0x6e760137,0x6e760157,333)
    checkbox("Recenter",0x6e760134,366)
    section("Graphics",399)
    choice("Eye",0x6e760135,0x6e760154,427)
    items.extend([label("Active","29,459,570,485",0x6e760143),
                  label("Restart","29,485,570,532",0x6e760144)])
    restore=identify(clone(0xa83f6212),0x6e760120)
    localized(restore,"TooltipText","ResetTip")
    new_children(pane,items+[restore])
    new_children(frame,[pane]+chrome)
    return ET.tostring(graph,encoding="utf-8",xml_declaration=True)


def strings(path):
    rows=list(csv.reader(path.open(encoding="utf8"),delimiter="\t"))
    keys=rows[0][1:]
    with path.with_name("wish_controls.tsv").open(encoding="utf8") as file:
        wishes={int(locale,16):(accept,cancel,button_a,pad,secondary) for locale,accept,cancel,button_a,pad,secondary in csv.reader(file,delimiter="\t")}
    assert set(wishes)=={0,*range(2,22)}
    tables={}
    for row in rows[1:]:
        assert len(row)==len(keys)+1 and all(row),row[0]
        lang=int(row[0],16)
        assert lang not in tables
        # Private keys only. Keep the desktop string tables intact.
        accept,cancel,button_a,pad,secondary=wishes[lang]
        entries=[(fnv(PREFIX+key),text) for key,text in zip(keys,row[1:])]
        entries.extend((fnv(PREFIX+key),value) for key,value in
                       (("WishAccept",accept),("WishCancel",cancel),("WishCancelA",button_a),
                        ("WishCancelPad",pad),("WishCancelSecondary",secondary)))
        data=bytearray(struct.pack("<4sBHI6x",b"STBL",2,0,len(entries)))
        for key,text in entries:
            value=text.encode("utf-16le")
            data.extend(struct.pack("<QI",key,len(value)//2))
            data.extend(value)
        tables[lang]=data
    assert set(tables)=={0,*range(2,22)}
    return tables


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ui_package",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    records=[]
    def add(name,type_id,instance,data):
        (args.output/name).write_bytes(data)
        records.append(dict(name=name,type=type_id,instance="%016X"%instance))
    add("VrOptions.layout",LAYOUT,fnv("TS3VROptionsDialog"),layout(args.ui_package))
    own=Path(__file__).resolve().parents[1]/"src/managed/TS3VR.Options"
    for lang,data in strings(own/"strings.tsv").items():
        add("Strings-%02X.stbl"%lang,STBL,(fnv("TS3VR.Options.Strings")&0x00ffffffffffffff)|(lang<<56),data)
    add("Tuning.xml",0x0333406c,fnv("TS3VR.Options.Integration"),b'<base><Current_Tuning><kInstantiator value="True" /></Current_Tuning></base>')
    (args.output/"records.json").write_text(json.dumps(records,indent=2),encoding="utf8")


if __name__=="__main__":
    main()
