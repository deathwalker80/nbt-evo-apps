/* link only: empty; the plugin only needs the NEEDED entry, as the delivered builds have */
.text
.globl __corefw_stub
.type __corefw_stub,%function
__corefw_stub:
  bx lr
