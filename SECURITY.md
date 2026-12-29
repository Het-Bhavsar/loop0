# Security

LOOPØ handles health data, so security reports matter. Please do not open a public issue. Use GitHub's
[private advisory form](https://github.com/Het-Bhavsar/loop0/security/advisories/new) and say what is affected, how to
reproduce it and what it could lead to. You will get an answer within a week.

In scope: the Bluetooth interface, the data on the band and the phone, and debug access.

Known gap: the update over Bluetooth has only run on a computer. Do not hand out bands before it has worked on a real one.

What is not protected yet:

- **The band can be recognised.** It always uses the same Bluetooth address, so somebody with receivers in several places can tell that the same band came by. Hiding the
  address (Bluetooth privacy) is not switched on, because we could not try yet whether every phone finds its band again with it.
- **The battery level is public** to anybody who connects to the band. Zephyr's battery service has no setting for that. The pulse and all other data need a paired phone.
- **Pairing asks no code.** The band has no screen and no buttons. Somebody who listens at the very moment of the first pairing with special equipment, and steps in between,
  could read along. Pair where you are alone.
- **Whoever holds the band can read it.** Four double taps on the charger make it forget its phone. The minutes and raw signals on it stay, and the next phone that pairs can
  read them. That is what lets you change your phone without losing nights, and it lets a thief in too. Delete the data on the band before you give it away.
- **A stranger can keep trying.** One phone at a time can connect. The band ends a link that does not pair after 30 seconds when it already knows a phone, or after 2 minutes
  when it knows none, but somebody who connects again and again can get in the way of your phone while they are near. They learn nothing but the battery level.

**Safety problems with the electrodes, the battery or the charger are not secret.** Open an issue for those.
