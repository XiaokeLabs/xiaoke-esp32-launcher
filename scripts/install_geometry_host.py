"""Compile the actual HTTP source-table checks into the host artifact gate."""
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]


def function(source,signature):
    start=source.index(signature);brace=source.index('{',start);depth=1;end=brace+1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[start:end]


def write_header(directory):
    source=(ROOT/'main/network/http_client.cpp').read_text()
    functions='\n'.join(function(source,signature) for signature in [
        'esp_partition_subtype_t data_subtype(', 'bool valid_table_geometry(',
        'bool recovery_boundaries_match(', 'bool source_table_matches('])
    stub=(ROOT/'scripts/tests/install_geometry_stubs.hpp').read_text()
    (directory/'installer_geometry_host.hpp').write_text(stub+'\n'+functions)
