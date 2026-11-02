package org.pad7.prismanative.lighting;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;
class SolarEnvironmentTest {
    @Test void nightCannotGenerateDirectSunlight() {
        var night = new SolarEnvironment(0.4f,-0.8f,0.4f,0f,0f,0f);
        assertEquals(0f,night.directSun());
        assertEquals(0f,night.underwaterSun());
        assertEquals(0f,night.ambientSky());
    }
    @Test void stormsReduceDirectLight() {
        var clear = new SolarEnvironment(0.4f,0.9f,0.4f,1f,0f,0f);
        var storm = new SolarEnvironment(0.4f,0.9f,0.4f,1f,1f,1f);
        assertTrue(storm.directSun() < clear.directSun());
        assertTrue(storm.ambientSky() < clear.ambientSky());
    }
    @Test void solarDirectionIsNormalized() {
        var sun = new SolarEnvironment(2f,3f,4f,1f,0f,0f);
        assertEquals(1.0,Math.sqrt(sun.sunX()*sun.sunX()+sun.sunY()*sun.sunY()
                +sun.sunZ()*sun.sunZ()),0.0001);
    }
    @Test void invalidInputsRejected() {
        assertThrows(IllegalArgumentException.class, () ->
                new SolarEnvironment(0,0,0,1,0,0));
        assertThrows(IllegalArgumentException.class, () ->
                new SolarEnvironment(1,1,1,1.2f,0,0));
    }
}
