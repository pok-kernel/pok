--                               POK header
--
-- The following file is a part of the POK project. Any modification should
-- be made according to the POK licence. You CANNOT use this file or a part
-- of a file for your own project.
--
-- For more information on the POK licence, please see our LICENCE FILE
--
-- Please follow the coding guidelines described in doc/CODING_GUIDELINES
--
--                                      Copyright (c) 2007-2026 POK team

-- Copyright (c) 2026 POK team
with Interfaces; use Interfaces;
with System;

package Board with Preelaborate is
   procedure Init (Period_NS : Unsigned_32)
     with Export, Convention => C, External_Name => "pok_lab_init";
   procedure UART_IRQ
     with Export, Convention => C, External_Name => "pok_lab_usart1_irq";
   procedure Scan_IRQ
     with Export, Convention => C, External_Name => "pok_lab_tim2_irq";
   procedure Receive (Buffer : System.Address)
     with Export, Convention => C, External_Name => "pok_lab_receive";
   function Frame_Pending return Unsigned_32
     with Export, Convention => C, External_Name => "pok_lab_frame_pending";
   procedure Display (Update : Unsigned_32)
     with Export, Convention => C, External_Name => "pok_lab_display";
   procedure Link (Active, Phase : Unsigned_32)
     with Export, Convention => C, External_Name => "pok_lab_link";
end Board;
