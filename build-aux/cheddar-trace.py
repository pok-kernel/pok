#!/usr/bin/env python3
#                               POK header
#
# The following file is a part of the POK project. Any modification should
# be made according to the POK licence. You CANNOT use this file or a part
# of a file for your own project.
#
# For more information on the POK licence, please see our LICENCE FILE
#
# Please follow the coding guidelines described in doc/CODING_GUIDELINES
#
#                                      Copyright (c) 2026 POK team

"""Extract Cheddar XML documents from an instrumented POK serial log."""

import argparse
from pathlib import Path
from xml.etree import ElementTree


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('serial_log', type=Path)
    parser.add_argument('output_dir', type=Path)
    args = parser.parse_args()
    misc = Path(__file__).resolve().parents[1] / 'misc'
    prefix = '[INSTRUMENTATION][CHEDDAR]'
    lines = args.serial_log.read_text(errors='replace').splitlines()

    def records(kind):
        marker = prefix + '[' + kind + ']'
        return '\n'.join(line.removeprefix(marker) for line in lines
                         if line.startswith(marker))

    arch, events = records('ARCHI'), records('EVENTS')
    if not arch or not events:
        parser.error('serial log lacks Cheddar architecture or event records')
    arch_tail = '</tasks>' if '<tasks>' in arch else '</address_spaces>'
    documents = {
        'cheddar-events': events + '\n</processor>\n</event_table>\n',
        'cheddar-archi': (
            '<cheddar><processors><processor><name>pokkernel</name>'
            '<scheduler> HIERARCHICAL_CYCLIC_PROTOCOL </scheduler>'
            '<network_link> No_Network </network_link></processor></processors>\n'
            + arch + '\n' + arch_tail + '\n</cheddar>\n'
        ),
    }
    output = {}
    for name, body in documents.items():
        doc = (misc / (name + '-header.xml')).read_text() + body
        try:
            ElementTree.fromstring(doc)
        except ElementTree.ParseError as error:
            parser.error(f'{name}: invalid XML: {error}')
        output[name] = doc
    args.output_dir.mkdir(parents=True, exist_ok=True)
    for name, doc in output.items():
        (args.output_dir / (name + '.xml')).write_text(doc)


if __name__ == '__main__':
    main()
