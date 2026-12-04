# Sour Platinum TODO

Ideas and planned work that hasn't been started yet.

## Battle

- [x] **Gen 5 style ability notifications.** Show a banner with the Pokémon and its ability name whenever an ability
  activates in battle (on switch-in for Intimidate and weather abilities, when Static or Rough Skin trigger, and so on),
  like in Black and White, instead of only the text message. Needs a battle UI element for the banner and a hook
  where the ability messages are shown in the battle scripts.
- [x] **Fix Night Shade's horizontal position on the opponent.** When Night Shade targets the opponent, the animation's
  horizontal pixel position is off and needs adjusting.

## Overworld

- [x] **Give the Secret Key for Rotom's room.** Grant the Secret Key after the player catches Rotom, and remove the
  Mystery Gift and Wonder Card requirements for entering the room. Having the key in the bag should be all that's needed.

## Online

- [ ] **Move to the TWL SDK for WPA/WPA2 Wi-Fi.** After the 60 fps overworld work is finished, bring in the TWL SDK so
  the game can connect to WPA and WPA2 networks instead of only WEP.
