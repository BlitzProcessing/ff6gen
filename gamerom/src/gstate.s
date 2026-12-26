    .section .bss.gstate,"aw",@nobits
    .balign 2
    .globl gstate
gstate:
    .globl party_slot
party_slot:     .space 4
    .globl cur_party
cur_party:      .space 1
    .globl default_party
default_party:  .space 1
    .globl game_time
game_time:      .space 4
    .globl gil
gil:            .space 4
    .globl steps_taken
steps_taken:    .space 4
    .globl char_flags
char_flags:     .space 16
    .globl chars
chars:          .space 16 * 38
    .globl event_bits
event_bits:     .space 224
    .globl battle_switches
battle_switches: .space 32
    .globl treasure_bits
treasure_bits:  .space 64
    .globl items
items:          .space 256
    .globl item_qty
item_qty:       .space 256
    .globl parent
parent:         .space 6
    .globl battle_counter
battle_counter: .space 2
    .globl event_vars
event_vars:     .space 32
    .globl song_map
song_map:       .space 1
    .globl known_dances
known_dances:   .space 1
    .globl rng_ptr1
rng_ptr1:       .space 1
    .globl rng_ptr2
rng_ptr2:       .space 1
    .globl rng_add1
rng_add1:       .space 1
    .globl rng_add2
rng_add2:       .space 1
    .globl rng_f
rng_f:          .space 1
    .globl known_swdtech
known_swdtech:  .space 1
    .globl known_blitz
known_blitz:    .space 1
    .globl known_lore
known_lore:     .space 3
    .globl known_rage
known_rage:     .space 32
    .globl espers_owned
espers_owned:   .space 4
    .globl morph_counter
morph_counter:  .space 1
    .globl party_zs
party_zs:       .space 8
    .globl spell_pct
spell_pct:      .space 12 * 54
    .globl veldt_bits
veldt_bits:     .space 64
    .globl gstate_end
gstate_end:
