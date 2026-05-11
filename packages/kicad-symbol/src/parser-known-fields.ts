export const ROOT_KNOWN = new Set(['version', 'generator', 'generator_version', 'symbol']);

export const SYMBOL_KNOWN = new Set([
  'pin_names',
  'pin_numbers',
  'exclude_from_sim',
  'in_bom',
  'on_board',
  'in_pos_files',
  'duplicate_pin_numbers_are_jumpers',
  'property',
  'symbol',
  'embedded_fonts',
  'extends',
  'rectangle',
  'polyline',
  'circle',
  'arc',
  'bezier',
  'text',
  'pin'
]);

export const UNIT_KNOWN = new Set(['rectangle', 'polyline', 'circle', 'arc', 'bezier', 'text', 'pin']);
export const PROPERTY_KNOWN = new Set(['at', 'show_name', 'do_not_autoplace', 'hide', 'effects']);
export const GRAPHIC_KNOWN = new Set(['start', 'end', 'pts', 'center', 'radius', 'mid', 'stroke', 'fill', 'at', 'effects']);
export const PIN_KNOWN = new Set(['at', 'length', 'hide', 'name', 'number']);
