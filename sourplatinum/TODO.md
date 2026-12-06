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
- [ ] **Test the online servers on hardware.** The Wi-Fi settings screen can choose Pokémon Classic Network, Wiimmfi or
  the console's DNS settings. Wiimmfi has been offline since late November 2026 after a server breach, and Pokémon
  Classic Network logs in through it, so both give error 23401 (a retail cartridge does too). Retest once Wiimmfi is
  back. Networks that force their own DNS (such as Vodafone's "Secure DNS") stop the DNS-based services from working.
- [ ] **Show other players in the overworld and Underground.** Local and online multiplayer where other players can be
  seen moving around in the overworld and the Underground, and the player can interact with them like in the Union Room.
- [ ] **Host a SourPlatinum server.** Needed for the online overworld feature, and could be added as another "Server"
  option in the Wi-Fi settings.
  - GitHub can store the server code, but GitHub Pages only serves static files and can't run a game server. It needs a
    small host that runs all the time, such as a VPS or a provider's free plan.
  - [pkmn-classic-framework](https://github.com/mm201/pkmn-classic-framework), the open-source server behind Pokémon
    Classic Network, is a good starting point.
